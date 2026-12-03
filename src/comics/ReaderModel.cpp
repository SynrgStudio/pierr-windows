#include "ReaderModel.h"

#include "App.h"
#include "Async.h"
#include "ComicArchive.h"
#include "ComicImages.h"
#include "Opds.h"
#include "Paths.h"
#include "Reading.h"
#include "Remote.h"
#include "Strings.h"
#include "Suwayomi.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QThreadPool>
#include <QUrl>
#include <QXmlStreamReader>

#include <algorithm>

namespace {
constexpr qint64 kCacheLimit = 2LL * 1024 * 1024 * 1024;

QString pagesRoot() { return Paths::ensure(Paths::cache() + "/comics/pages"); }

/** Where an archive's pages go: named by the file and its size and date, so a changed file is new. */
QString cacheDirFor(const QString &path)
{
    const QFileInfo info(path);
    const QByteArray key = (QDir::cleanPath(path) + '|' + QString::number(info.size()) + '|' + QString::number(info.lastModified().toMSecsSinceEpoch())).toUtf8();
    return pagesRoot() + "/" + QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex().left(20));
}

/** ComicInfo.xml says the book reads right to left (manga). */
bool readsRightToLeft(const QByteArray &comicInfo)
{
    QXmlStreamReader xml(comicInfo);
    while (!xml.atEnd())
        if (xml.readNextStartElement() && xml.name() == QLatin1String("Manga")) return xml.readElementText().trimmed() == QLatin1String("YesAndRightToLeft");
    return false;
}

/** Keeps the extracted pages under the limit: the chapters read longest ago go first. */
void trimCache(const QString &keep)
{
    struct Entry { QString dir; qint64 bytes; QDateTime used; };
    QList<Entry> entries;
    qint64 total = 0;
    for (const QFileInfo &dir : QDir(pagesRoot()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        qint64 bytes = 0;
        for (QDirIterator it(dir.filePath(), QDir::Files); it.hasNext();) bytes += it.nextFileInfo().size();
        const QFileInfo manifest(dir.filePath() + "/pages.json");
        entries.append({dir.filePath(), bytes, manifest.exists() ? manifest.lastModified() : dir.lastModified()});
        total += bytes;
    }
    if (total <= kCacheLimit) return;
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.used < b.used; });
    for (const Entry &e : entries) {
        if (total <= kCacheLimit * 3 / 4) break;
        if (QDir::cleanPath(e.dir) == QDir::cleanPath(keep)) continue;
        QDir(e.dir).removeRecursively();
        total -= e.bytes;
    }
}
/** What a failed request means for the reader: "auth", "gone" (the server says it isn't there), or its text. */
QString errorFor(const HttpError &e)
{
    if (e.code == 401 || e.code == 403) return QStringLiteral("auth");
    if (e.code == 404 || e.code == 410) return QStringLiteral("gone");
    return e.text;
}

/** Remembers an archive's or a stream's pages once they're all out, so next time opens at once. */
void writeManifest(const QString &dir, const QStringList &names, const QVector<QSize> &sizes, const QByteArray &comicInfo)
{
    QJsonArray pages;
    for (int i = 0; i < names.size(); ++i) pages.append(QJsonObject{{"file", names[i]}, {"w", sizes[i].width()}, {"h", sizes[i].height()}});
    QSaveFile out(dir + "/pages.json");
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(QJsonObject{{"pages", pages}, {"comicInfo", QString::fromUtf8(comicInfo)}}).toJson(QJsonDocument::Compact));
        out.commit();
    }
}

/** Books downloaded from servers: the 30 opened most lately stay. */
void trimDownloads(const QString &keep)
{
    QFileInfoList files = QDir(QFileInfo(keep).path()).entryInfoList(QDir::Files, QDir::Time);
    for (int i = 30; i < files.size(); ++i)
        if (files[i].filePath() != keep) QFile::remove(files[i].filePath());
}
}

void ReaderModel::Sink::post(std::function<void(ReaderModel *)> fn) const
{
    QMetaObject::invokeMethod(qApp, [self = self, stop = stop, fn = std::move(fn)] {
        if (self && !*stop) fn(self);
    }, Qt::QueuedConnection);
}

void ReaderModel::Sink::counted(int n, QByteArray comicInfo) const
{
    post([n, comicInfo](ReaderModel *m) {
        if (readsRightToLeft(comicInfo)) m->m_hint = QStringLiteral("rtl");
        if (n > 0) {
            m->beginInsertRows({}, 0, n - 1);
            m->m_pages.resize(n);
            m->endInsertRows();
        }
        Q_EMIT m->countChanged();
        if (n == 0) {
            m->m_loading = false;
            m->m_error = QStringLiteral("no pages");
            Q_EMIT m->progressChanged();
        }
    });
}

void ReaderModel::Sink::landed(int i, QString file, QSize size) const
{
    post([=](ReaderModel *m) { m->pageLanded(i, file, size); });
}

void ReaderModel::Sink::failed(QString error) const
{
    post([error](ReaderModel *m) {
        m->m_loading = false;
        m->m_download = -1;
        m->m_error = error;
        // Not there anymore (a file deleted, a source removed): out of "Continue reading", with its
        // progress kept for if it comes back. A network that's down is no reason.
        if (error == QLatin1String("missing") || error == QLatin1String("gone") || error == QLatin1String("format")) {
            const QString series = m->m_series.value("key").toString();
            const auto entry = App::instance().reading()->get(m->chapter().value("key").toString());
            if (entry && !entry->dismissed) {
                App::instance().reading()->dismiss(series);
                Q_EMIT App::instance().notice(Strings::get("reader_unavailable"));
            }
        }
        Q_EMIT m->progressChanged();
    });
}

namespace {
/** Pages already out (an archive opened before, or a stream read before): true if there were. */
bool loadManifest(const QString &dir, const ReaderModel::Sink &sink)
{
    QFile manifest(dir + "/pages.json");
    if (!manifest.open(QIODevice::ReadOnly)) return false;
    const QJsonObject json = QJsonDocument::fromJson(manifest.readAll()).object();
    manifest.close();
    const QJsonArray pages = json.value("pages").toArray();
    sink.counted(int(pages.size()), json.value("comicInfo").toString().toUtf8());
    for (int i = 0; i < pages.size(); ++i) {
        const QJsonObject p = pages[i].toObject();
        sink.landed(i, dir + "/" + p.value("file").toString(), QSize(p.value("w").toInt(), p.value("h").toInt()));
    }
    // Marks it as read lately, for the cache's clean-up.
    if (manifest.open(QIODevice::ReadWrite)) {
        manifest.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
        manifest.close();
    }
    return true;
}

/** A comic file or a folder of images (on a worker thread). */
void loadFromDisk(const QString &path, const ReaderModel::Sink &sink)
{
    const QFileInfo info(path);
    if (!info.exists()) return sink.failed(QStringLiteral("missing"));
    if (info.isDir()) {
        const auto listing = ComicArchive::list(path);
        sink.counted(int(listing.pages.size()), listing.comicInfo);
        for (int i = 0; i < listing.pages.size() && !*sink.stop; ++i) {
            const QString file = QDir(path).filePath(listing.pages[i]);
            sink.landed(i, file, QImageReader(file).size());
        }
        return;
    }
    const QString dir = cacheDirFor(path);
    if (loadManifest(dir, sink)) return;
    const auto listing = ComicArchive::list(path);
    if (!listing.error.isEmpty() && listing.pages.isEmpty()) return sink.failed(listing.error);
    sink.counted(int(listing.pages.size()), listing.comicInfo);
    QVector<QSize> sizes(listing.pages.size());
    QStringList names;
    for (int i = 0; i < listing.pages.size(); ++i) names.append(ComicArchive::pageFileName(i, listing.pages[i]));
    const QString error = ComicArchive::extract(path, listing, dir, [&](int i) {
        if (*sink.stop) return false;
        const QString file = dir + "/" + names[i];
        sizes[i] = QImageReader(file).size();
        sink.landed(i, file, sizes[i]);
        return true;
    });
    if (*sink.stop) return;
    if (!error.isEmpty()) return sink.failed(error);
    writeManifest(dir, names, sizes, listing.comicInfo);
    trimCache(dir);
}
}

ReaderModel::ReaderModel(QObject *parent) : QAbstractListModel(parent)
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(1500);
    connect(&m_saveTimer, &QTimer::timeout, this, &ReaderModel::save);
}

ReaderModel::~ReaderModel()
{
    if (m_stop) *m_stop = true;
}

int ReaderModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_pages.size()); }

QVariant ReaderModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_pages.size()) return {};
    const Page &p = m_pages[index.row()];
    switch (role) {
    case FileRole: return p.file.isEmpty() ? QString() : ComicImages::idFor(p.file);
    case WidthRole: return p.size.width();
    case HeightRole: return p.size.height();
    case ReadyRole: return !p.file.isEmpty();
    }
    return {};
}

QHash<int, QByteArray> ReaderModel::roleNames() const
{
    return {{FileRole, "pageId"}, {WidthRole, "pageWidth"}, {HeightRole, "pageHeight"}, {ReadyRole, "ready"}};
}

QString ReaderModel::modeChoice() const
{
    const QString choice = App::instance().reading()->modeOf(m_series.value("key").toString());
    return choice.isEmpty() ? QStringLiteral("auto") : choice;
}

void ReaderModel::open(const QVariantMap &request)
{
    m_series = request.value("series").toMap();
    m_chapters = request.value("chapters").toList();
    openChapter(request.value("index").toInt());
}

void ReaderModel::openChapter(int index)
{
    if (index < 0 || index >= m_chapters.size()) return;
    if (m_index >= 0) {
        m_saveTimer.stop();
        save();
    }
    m_index = index;
    const auto saved = App::instance().reading()->get(chapter().value("key").toString());
    m_read = saved && saved->read;
    // A chapter already read starts over; one half read carries on.
    m_startPage = saved && !saved->read ? saved->page : 0;
    m_startOffset = saved && !saved->read ? saved->offset : 0;
    m_page = m_startPage;
    m_offset = m_startOffset;
    Q_EMIT chapterChanged();
    Q_EMIT pageChanged();
    load();
}

void ReaderModel::load()
{
    if (m_stop) *m_stop = true;
    auto stop = m_stop = std::make_shared<std::atomic<bool>>(false);
    beginResetModel();
    m_pages.clear();
    endResetModel();
    m_ready = 0;
    m_error.clear();
    m_loading = true;
    m_download = -1;
    m_mode.clear();
    m_hint.clear();
    m_spreads.clear();
    Q_EMIT countChanged();
    Q_EMIT progressChanged();
    Q_EMIT modeChanged();
    Q_EMIT spreadsChanged();

    const QVariantMap source = chapter().value("source").toMap();
    const QString kind = source.value("kind").toString();
    const Sink sink{QPointer<ReaderModel>(this), stop};
    if (kind == QLatin1String("file") && !source.value("path").toString().isEmpty()) {
        const QString path = source.value("path").toString();
        QThreadPool::globalInstance()->start([sink, path] { loadFromDisk(path, sink); });
    } else if (kind == QLatin1String("pse")) {
        loadStream(source, sink);
    } else if (kind == QLatin1String("download")) {
        loadDownload(source, sink);
    } else if (kind == QLatin1String("opdsEntry")) {
        // The chapter's own entry first: it has the pages (or the download).
        const QString server = source.value("server").toString();
        const QUrl url(source.value("url").toString());
        const Headers auth = App::instance().reading()->authHeaders(server);
        Async::launch([sink, server, url, auth]() -> QCoro::Task<void> {
            Opds::Feed feed;
            co_await Suwayomi::wake(server);
            try {
                feed = Opds::parse(co_await Remote::get(url, auth, 60'000), url);
            } catch (const HttpError &e) {
                sink.failed(errorFor(e));
                co_return;
            }
            if (!sink.self || *sink.stop) co_return;
            for (const Opds::Entry &e : feed.entries) {
                if (!e.stream.isEmpty() && e.pages > 0) {
                    sink.self->loadStream({{"server", server}, {"stream", e.stream}, {"pages", e.pages}}, sink);
                    co_return;
                }
                if (!e.acquisitions.isEmpty()) {
                    sink.self->loadDownload({{"server", server}, {"href", e.acquisitions[0].first.toString()},
                                             {"ext", Opds::extensionFor(e.acquisitions[0].second, e.acquisitions[0].first)}}, sink);
                    co_return;
                }
            }
            sink.failed(QStringLiteral("format"));
        });
    } else {
        sink.failed(QStringLiteral("unknown source"));
    }
}

void ReaderModel::loadStream(const QVariantMap &source, const Sink &sink)
{
    const QString server = source.value("server").toString();
    const QString stream = source.value("stream").toString();
    const int count = source.value("pages").toInt();
    const QString dir = pagesRoot() + "/" + QString::fromLatin1(QCryptographicHash::hash((server + '|' + stream).toUtf8(), QCryptographicHash::Sha1).toHex().left(20));
    if (loadManifest(dir, sink)) return;
    if (count <= 0) return sink.failed(QStringLiteral("no pages"));
    sink.counted(count, {});
    const Headers auth = App::instance().reading()->authHeaders(server);
    QDir().mkpath(dir);
    // Pages come in order, three at a time; each one shows as it lands.
    auto names = std::make_shared<QStringList>(QStringList(count));
    auto sizes = std::make_shared<QVector<QSize>>(count);
    auto next = std::make_shared<int>(0);
    auto running = std::make_shared<int>(0);
    auto failed = std::make_shared<bool>(false);
    for (int worker = 0; worker < 3; ++worker) {
        ++*running;
        Async::launch([=]() -> QCoro::Task<void> {
            co_await Suwayomi::wake(server);
            while (!*sink.stop && !*failed && *next < count) {
                const int i = (*next)++;
                try {
                    const QByteArray bytes = co_await Remote::get(Opds::pageUrl(stream, i), auth);
                    const QString name = ComicArchive::pageFileName(i, "page." + Remote::imageExtension(bytes));
                    QSaveFile file(dir + "/" + name);
                    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) throw HttpError(0, file.errorString());
                    (*names)[i] = name;
                    (*sizes)[i] = QImageReader(dir + "/" + name).size();
                    sink.landed(i, dir + "/" + name, (*sizes)[i]);
                } catch (const HttpError &e) {
                    *failed = true;
                    sink.failed(errorFor(e));
                }
            }
            if (--*running == 0 && !*failed && !*sink.stop) {
                writeManifest(dir, *names, *sizes, {});
                trimCache(dir);
            }
        });
    }
}

void ReaderModel::loadDownload(const QVariantMap &source, const Sink &sink)
{
    const QString server = source.value("server").toString();
    const QUrl href(source.value("href").toString());
    if (href.isEmpty()) return sink.failed(QStringLiteral("unknown source"));
    const QString ext = source.value("ext").toString().isEmpty() ? QStringLiteral("cbz") : source.value("ext").toString();
    if (!ComicArchive::isComicFile("book." + ext)) return sink.failed(QStringLiteral("format"));
    const QString path = Paths::ensure(Paths::cache() + "/comics/downloads") + "/" +
                         QString::fromLatin1(QCryptographicHash::hash((server + '|' + href.toString()).toUtf8(), QCryptographicHash::Sha1).toHex().left(20)) + "." + ext;
    if (QFileInfo::exists(path)) {
        QThreadPool::globalInstance()->start([sink, path] { loadFromDisk(path, sink); });
        return;
    }
    m_download = 0;
    Q_EMIT progressChanged();
    const Headers auth = App::instance().reading()->authHeaders(server);
    Async::launch([sink, href, auth, path, server]() -> QCoro::Task<void> {
        co_await Suwayomi::wake(server);
        try {
            co_await Remote::download(href, auth, path, [sink](double fraction) {
                if (sink.self && !*sink.stop) {
                    sink.self->m_download = fraction;
                    Q_EMIT sink.self->progressChanged();
                }
            });
        } catch (const HttpError &e) {
            sink.failed(errorFor(e));
            co_return;
        }
        if (!sink.self || *sink.stop) co_return;
        sink.self->m_download = -1;
        Q_EMIT sink.self->progressChanged();
        trimDownloads(path);
        QThreadPool::globalInstance()->start([sink, path] { loadFromDisk(path, sink); });
    });
}

void ReaderModel::pageLanded(int index, const QString &file, QSize size)
{
    if (index < 0 || index >= m_pages.size() || !m_pages[index].file.isEmpty()) return;
    m_pages[index] = {file, size};
    ++m_ready;
    if (m_ready == m_pages.size()) m_loading = false;
    Q_EMIT dataChanged(this->index(index), this->index(index));
    Q_EMIT progressChanged();
    decideMode();
    if (m_mode == QLatin1String("double")) computeSpreads();
}

void ReaderModel::decideMode()
{
    if (!m_mode.isEmpty()) return;
    const QString choice = modeChoice();
    if (choice != QLatin1String("auto")) {
        m_mode = choice;
    } else {
        // Long strips read top to bottom; pages of the usual shape, one at a time.
        QList<double> ratios;
        for (const Page &p : m_pages)
            if (!p.file.isEmpty() && p.size.width() > 0) ratios.append(double(p.size.height()) / p.size.width());
        if (ratios.size() < std::min<qsizetype>(3, m_pages.size())) return;
        std::sort(ratios.begin(), ratios.end());
        const double median = ratios[ratios.size() / 2];
        m_mode = median > 2.0 ? QStringLiteral("vertical") : m_hint == QLatin1String("rtl") ? QStringLiteral("rtl") : QStringLiteral("ltr");
    }
    if (m_mode == QLatin1String("double")) computeSpreads();
    Q_EMIT modeChanged();
}

void ReaderModel::computeSpreads()
{
    QVariantList spreads;
    auto wide = [&](int i) { return m_pages[i].size.width() > m_pages[i].size.height(); };
    for (int i = 0; i < m_pages.size();) {
        // The cover, and pages already as wide as two, stand alone.
        if (i == 0 || wide(i) || i + 1 >= m_pages.size() || wide(i + 1)) {
            spreads.append(QVariant(QVariantList{i}));
            ++i;
        } else {
            spreads.append(QVariant(QVariantList{i, i + 1}));
            i += 2;
        }
    }
    if (spreads == m_spreads) return;
    m_spreads = spreads;
    Q_EMIT spreadsChanged();
}

void ReaderModel::setMode(const QString &choice)
{
    App::instance().reading()->setMode(m_series.value("key").toString(), choice);
    m_mode.clear();
    decideMode();
    Q_EMIT modeChanged();
}

void ReaderModel::setPosition(int page, double offset, bool atEnd)
{
    if (m_pages.isEmpty()) return;
    page = std::clamp(page, 0, int(m_pages.size()) - 1);
    if (atEnd) m_read = true;
    m_offset = std::clamp(offset, 0.0, 1.0);
    if (page != m_page) {
        m_page = page;
        Q_EMIT pageChanged();
    }
    m_saveTimer.start();
}

void ReaderModel::save()
{
    if (m_index < 0 || m_pages.isEmpty()) return;
    const QVariantMap c = chapter();
    ReadingProgress p;
    p.key = c.value("key").toString();
    p.series = m_series.value("key").toString();
    p.seriesTitle = m_series.value("title").toString();
    p.title = c.value("title").toString();
    p.cover = c.value("cover").toString().isEmpty() ? m_series.value("cover").toString() : c.value("cover").toString();
    p.page = m_page;
    p.pages = int(m_pages.size());
    p.offset = m_offset;
    p.read = m_read;
    p.source = c.value("source").toMap();
    App::instance().reading()->save(p);
}

void ReaderModel::finish()
{
    m_saveTimer.stop();
    save();
    App::instance().reading()->flush();
}
