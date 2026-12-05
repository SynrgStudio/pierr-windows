#include "Downloads.h"

#include "AddonRepository.h"
#include "Handoff.h"
#include "Async.h"
#include "Http.h"
#include "Metadata.h"
#include "PartialDownload.h"
#include "Paths.h"
#include "Registry.h"
#include "Settings.h"
#include "Strings.h"
#include "TorrentEngine.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkReply>
#include <QJsonObject>
#include <QSaveFile>
#include <QStorageInfo>
#include <QUrl>

#include <QCoro/QCoroNetworkReply>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <winioctl.h>
#include <io.h>
#endif

PIERR_REGISTER(Json::registerGadget<DownloadItem>(); Json::registerGadget<SavedSubtitle>());

using PartialDownload::ByteSpan;

namespace {
/** Readers pulling a torrent's part at once. */
constexpr int kPartReaders = 4;

/** Opens [file] for writing at any offset, as a sparse file: the parts never written (the hole of a
 *  download of only the rest of a video) take no disk space. */
bool openSparse(QFile &file)
{
    if (!file.open(QIODevice::ReadWrite)) return false;
#ifdef Q_OS_WIN
    DWORD bytes = 0;
    DeviceIoControl(HANDLE(_get_osfhandle(file.handle())), FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &bytes, nullptr);
#endif
    return true;
}

/** Copies only [spans] of [source] into [target] ([size] bytes; the rest stays a hole). */
bool copySpans(const QString &source, const QString &target, qint64 size, const QList<ByteSpan> &spans)
{
    QFile in(source), out(target);
    if (!in.open(QIODevice::ReadOnly) || !openSparse(out) || !out.resize(size)) return false;
    QByteArray buffer(1 << 20, Qt::Uninitialized);
    for (const ByteSpan &s : spans) {
        in.seek(s.start);
        out.seek(s.start);
        for (qint64 left = s.length(); left > 0;) {
            const qint64 n = in.read(buffer.data(), std::min<qint64>(buffer.size(), left));
            if (n <= 0 || out.write(buffer.constData(), n) != n) return false;
            left -= n;
        }
    }
    return true;
}
}

qint64 DownloadItem::savedBytes() const
{
    if (localFile().isEmpty()) return 0;
    return partial() ? total : QFileInfo(file).size();
}

QString DownloadItem::localFile() const
{
    if (status != Download::Status::Done || file.isEmpty() || !QFileInfo(file).isFile()) return {};
    return file;
}

PlaybackRequest DownloadItem::playback(qint64 resumeMs) const
{
    PlaybackRequest r;
    r.type = type;
    r.tmdbId = tmdbId;
    r.imdbId = imdbId;
    r.season = season;
    r.episode = episode;
    r.title = title;
    r.episodeTitle = episodeTitle;
    r.poster = poster;
    r.backdrop = backdrop;
    r.still = still;
    r.stream.url = QUrl::fromLocalFile(file).toString();
    r.stream.filename = QFileInfo(file).fileName();
    r.stream.addonName = Strings::get("downloads_downloaded");
    r.stream.label = stream.label;
    r.startPositionMs = std::max(resumeMs, fromMs);
    r.minPositionMs = fromMs;
    return r;
}

Downloads::Downloads(SettingsRepository *settings, ProgressRepository *progress, AddonRepository *addons, TorrentEngine *torrents, QObject *parent)
    : QObject(parent), m_store(QStringLiteral("downloads.json")), m_settings(settings), m_progress(progress), m_addons(addons), m_torrents(torrents)
{
    connect(&m_store, &StoreBase::changed, this, &Downloads::changed);
    connect(settings, &SettingsRepository::changed, this, &Downloads::changed);
}

QString Downloads::dir() const
{
    const QString chosen = m_settings->current().downloadFolder;
    return Paths::ensure(chosen.trimmed().isEmpty() ? Paths::defaultDownloads() : chosen);
}

std::optional<DownloadItem> Downloads::get(const QString &id) const
{
    for (const DownloadItem &d : m_store.value().items)
        if (d.id == id) return d;
    return std::nullopt;
}

std::optional<DownloadItem> Downloads::local(const QString &key) const
{
    const auto item = get(key);
    if (!item || item->localFile().isEmpty()) return std::nullopt;
    return item;
}

void Downloads::add(DownloadItem item)
{
    if (const auto previous = get(item.id)) deleteFiles(*previous);
    item.status = Download::Status::Queued;
    item.addedAt = QDateTime::currentMSecsSinceEpoch();
    m_store.update([&](DownloadData &d) {
        d.items.removeIf([&](const DownloadItem &x) { return x.id == item.id; });
        d.items.append(item);
    });
    m_store.writeNow();
    startQueue();
}

void Downloads::pause(const QString &id) { setStatus(id, Download::Status::Paused); }

void Downloads::resume(const QString &id)
{
    setStatus(id, Download::Status::Queued);
    startQueue();
}

void Downloads::remove(const QString &id)
{
    const auto item = get(id);
    if (!item) return;
    m_store.update([&](DownloadData &d) { d.items.removeIf([&](const DownloadItem &x) { return x.id == id; }); });
    m_store.writeNow();
    deleteFiles(*item);
}

void Downloads::openFolder() const { QDesktopServices::openUrl(QUrl::fromLocalFile(dir())); }

double Downloads::freeBytes() const { return double(QStorageInfo(dir()).bytesAvailable()); }

QString Downloads::formatBytes(double bytes)
{
    if (bytes >= 1073741824.0) return QString::number(bytes / 1073741824.0, 'f', 1) + " GB";
    if (bytes >= 1048576.0) return QString::number(bytes / 1048576.0, 'f', 0) + " MB";
    return QString::number(bytes / 1024.0, 'f', 0) + " KB";
}

QString Downloads::statusLine(const QVariantMap &map) const
{
    const DownloadItem item = Json::fromObject<DownloadItem>(QJsonObject::fromVariantMap(map));
    const QString sizes = item.total > 0 ? Strings::get("downloads_size_of", {formatBytes(item.bytes), formatBytes(item.total)}) : QString();
    // Only the rest of the video: from where it starts.
    const QString from = item.partial() ? Strings::get("downloads_from", {Handoff::clock(item.fromMs)}) + " · " : QString();
    auto with = [&](const QString &first) { return from + (sizes.isEmpty() ? first : first + " · " + sizes); };
    switch (item.status) {
    case Download::Status::Done: {
        QStringList parts{Strings::get("downloads_downloaded")};
        if (!item.localFile().isEmpty()) parts.append(formatBytes(double(item.savedBytes())));
        return from + parts.join(" · ");
    }
    case Download::Status::Downloading: {
        QStringList parts{QString::number(int(item.fraction() * 100)) + "%"};
        const QVariantMap speed = m_speed.value(item.id).toMap();
        if (speed.value("bps").toDouble() > 0) parts.append(formatBytes(speed.value("bps").toDouble()) + "/s");
        if (speed.value("peers").toInt() > 0) parts.append(Strings::plural("downloads_peers", speed.value("peers").toInt(), {speed.value("peers").toInt()}));
        if (!sizes.isEmpty()) parts.append(sizes);
        return from + parts.join(" · ");
    }
    case Download::Status::Queued: return with(Strings::get("downloads_queued"));
    case Download::Status::WaitingWifi: return with(Strings::get("downloads_waiting_wifi"));
    case Download::Status::Paused: return with(Strings::get("downloads_paused"));
    case Download::Status::Failed: return item.error.isEmpty() ? Strings::get("downloads_failed") : item.error;
    }
    return {};
}

QVariantMap Downloads::playback(const QVariantMap &map) const
{
    const DownloadItem item = Json::fromObject<DownloadItem>(QJsonObject::fromVariantMap(map));
    const auto p = m_progress->get(item.id);
    return Json::toMap(item.playback(p && !p->finished() && p->positionMs > 30'000 ? p->positionMs : 0));
}

void Downloads::resumePending()
{
    const auto &items = m_store.value().items;
    if (std::any_of(items.begin(), items.end(), [](const DownloadItem &d) { return d.active(); })) startQueue();
}

void Downloads::setStatus(const QString &id, Download::Status status, const QString &error)
{
    update(id, [&](DownloadItem &d) {
        d.status = status;
        d.error = error;
    });
}

void Downloads::update(const QString &id, const std::function<void(DownloadItem &)> &change)
{
    m_store.update([&](DownloadData &d) {
        for (DownloadItem &x : d.items)
            if (x.id == id) change(x);
    });
}

void Downloads::deleteFiles(const DownloadItem &item)
{
    if (!item.file.isEmpty()) QFile::remove(item.file);
    QFile::remove(partFile(item));
    for (const SavedSubtitle &s : item.subtitles) QFile::remove(QUrl(s.url).toLocalFile());
}

QString Downloads::subtitleSource(const QString &url) const
{
    if (!url.startsWith(QLatin1String("file://"))) return url;
    for (const DownloadItem &d : m_store.value().items)
        for (const SavedSubtitle &s : d.subtitles)
            if (s.url == url) return s.source;
    return url;
}

QString Downloads::partFile(const DownloadItem &item) const { return dir() + "/" + safeName(item) + ".part"; }
QString Downloads::safeName(const DownloadItem &item) { return QString(item.id).replace(':', '_'); }

double Downloads::usedBytes() const
{
    double total = 0;
    for (const DownloadItem &d : m_store.value().items) total += double(d.savedBytes());
    return total;
}

QVariantList Downloads::itemsQml() const
{
    QList<DownloadItem> sorted = m_store.value().items;
    std::stable_sort(sorted.begin(), sorted.end(), [](const DownloadItem &a, const DownloadItem &b) { return a.addedAt > b.addedAt; });
    return Json::toList(sorted);
}

void Downloads::setSpeed(const QString &id, qint64 bps, int peers)
{
    if (bps < 0) m_speed.remove(id);
    else m_speed.insert(id, QVariantMap{{"bps", bps}, {"peers", peers}});
    Q_EMIT speedChanged();
}

bool Downloads::stillWanted(const QString &id)
{
    const auto item = get(id);
    return item && item->status == Download::Status::Downloading;
}

void Downloads::startQueue()
{
    if (m_running) return;
    m_running = true;
    Async::launch([this]() -> QCoro::Task<void> {
        co_await runQueue();
        m_running = false;
    });
}

QCoro::Task<void> Downloads::runQueue()
{
    while (true) {
        std::optional<DownloadItem> next;
        for (const DownloadItem &d : m_store.value().items)
            if (d.status == Download::Status::Downloading || d.status == Download::Status::WaitingWifi) { next = d; break; }
        if (!next)
            for (const DownloadItem &d : m_store.value().items)
                if (d.status == Download::Status::Queued) { next = d; break; }
        if (!next) break;
        // Computers are on Wi-Fi or a cable: "Wi-Fi only" never waits here.
        setStatus(next->id, Download::Status::Downloading);
        try {
            co_await saveSubtitles(*next);
        } catch (...) {
        }
        try {
            const DownloadItem item = *get(next->id);
            const bool torrent = item.stream.url.isEmpty() && !item.stream.infoHash.isEmpty();
            if (torrent && item.partial()) co_await downloadTorrentPart(item);
            else if (torrent) co_await downloadTorrent(item);
            else if (item.partial()) co_await downloadHttpPart(item);
            else co_await downloadHttp(item);
        } catch (const HttpError &e) {
            if (const auto now = get(next->id); now && now->status == Download::Status::Downloading)
                setStatus(next->id, Download::Status::Failed, e.text.isEmpty() ? Strings::get("downloads_failed") : e.text);
        } catch (...) {
            if (const auto now = get(next->id); now && now->status == Download::Status::Downloading)
                setStatus(next->id, Download::Status::Failed, Strings::get("downloads_failed"));
        }
        setSpeed(next->id, -1);
        m_store.writeNow();
    }
}

QCoro::Task<void> Downloads::saveSubtitles(DownloadItem item)
{
    if (!item.subtitles.isEmpty() || item.imdbId.isEmpty()) co_return;
    const bool episode = item.season.isValid() && item.episode.isValid();
    const QString stremioId = episode ? QStringLiteral("%1:%2:%3").arg(item.imdbId).arg(item.season.toInt()).arg(item.episode.toInt()) : item.imdbId;
    const auto pref = m_progress->trackPref(item.type, item.tmdbId);
    const QString lang = pref && !pref->subtitle.isNull() ? pref->subtitle : m_settings->current().subtitleLanguage;
    std::optional<SubtitleChoice> chosen;
    if (pref && pref->subtitleChoice && pref->subtitleChoice->video == item.id && !pref->subtitleChoice->externalUrl.isEmpty()) chosen = pref->subtitleChoice;
    const QList<StremioSubtitle> all = co_await Async::orDefault(m_addons->subtitles(Media::stremio(item.type), stremioId));
    QList<StremioSubtitle> picks;
    if (chosen) {
        auto it = std::find_if(all.begin(), all.end(), [&](const StremioSubtitle &s) { return s.url == chosen->externalUrl; });
        picks.append(it != all.end() ? *it : StremioSubtitle{chosen->externalId, chosen->externalUrl, chosen->language});
    }
    if (!lang.isEmpty()) {
        int n = 0;
        for (const StremioSubtitle &s : all)
            if (Languages::matches(s.lang, lang) && n++ < 3) picks.append(s);
    }
    QList<SavedSubtitle> saved;
    QSet<QString> seen;
    for (const StremioSubtitle &sub : picks) {
        if (seen.contains(sub.url) || saved.size() >= 4) continue;
        seen.insert(sub.url);
        try {
            const QByteArray data = co_await Http::instance().get(QUrl(sub.url));
            QString ext = sub.url.section('?', 0, 0).section('.', -1).toLower();
            if (!QStringList{"srt", "vtt", "ass", "ssa"}.contains(ext)) ext = "srt";
            const QString path = dir() + "/" + safeName(item) + ".sub" + QString::number(saved.size()) + "." + ext;
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly)) continue;
            file.write(data);
            if (!file.commit()) continue;
            saved.append({QUrl::fromLocalFile(path).toString(), sub.url, sub.lang});
        } catch (...) {
        }
    }
    if (!saved.isEmpty()) update(item.id, [&](DownloadItem &d) { d.subtitles = saved; });
}

QCoro::Task<void> Downloads::downloadTorrent(DownloadItem item)
{
    const TorrentStream torrent = co_await m_torrents->openForDownload(item.stream);
    while (true) {
        if (!stillWanted(item.id)) {
            co_await m_torrents->pause(torrent.torrentId);
            co_return;
        }
        std::optional<FileProgress> p;
        try {
            p = co_await m_torrents->fileProgress(torrent.torrentId, torrent.fileIdx);
        } catch (...) {
        }
        if (p) {
            update(item.id, [&](DownloadItem &d) {
                d.bytes = p->done;
                d.total = p->total;
            });
            setSpeed(item.id, p->downloadBps, p->peers);
            if (p->complete() && !p->file.isEmpty() && QFileInfo(p->file).isFile()) {
                // Being watched right now (same source): moving the file would cut the stream.
                while (m_torrents->isStreaming(torrent.torrentId)) co_await Async::sleep(2'000);
                co_await m_torrents->forget(torrent.torrentId);
                const QString ext = QFileInfo(p->file).suffix().isEmpty() ? QStringLiteral("mkv") : QFileInfo(p->file).suffix();
                const QString target = dir() + "/" + safeName(item) + "." + ext;
                QFile::remove(target);
                // Same drive as the cache: a rename; another drive: a copy.
                if (!QFile::rename(p->file, target)) {
                    QFile::copy(p->file, target);
                    QFile::remove(p->file);
                }
                update(item.id, [&](DownloadItem &d) {
                    d.status = Download::Status::Done;
                    d.file = target;
                    d.bytes = p->total;
                    d.total = p->total;
                    d.error.clear();
                });
                Q_EMIT finished(item.id);
                co_return;
            }
        }
        co_await Async::sleep(1'000);
    }
}

QCoro::Task<void> Downloads::downloadHttp(DownloadItem item)
{
    const QString url = item.stream.url;
    if (url.isEmpty()) throw HttpError(0, Strings::get("downloads_no_link"));
    const QString part = partFile(item);
    QString ext = QFileInfo(item.stream.filename.isEmpty() ? url.section('?', 0, 0) : item.stream.filename).suffix();
    if (ext.size() < 2 || ext.size() > 4) ext = "mkv";
    const QString target = dir() + "/" + safeName(item) + "." + ext;
    const qint64 already = QFileInfo(part).exists() ? QFileInfo(part).size() : 0;

    QNetworkRequest request{QUrl(url)};
    request.setRawHeader("User-Agent", Http::userAgent());
    for (auto it = item.stream.headers.begin(); it != item.stream.headers.end(); ++it) request.setRawHeader(it.key().toUtf8(), it.value().toString().toUtf8());
    if (already > 0) request.setRawHeader("Range", "bytes=" + QByteArray::number(already) + "-");
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setTransferTimeout(60'000);
    std::unique_ptr<QNetworkReply, void (*)(QNetworkReply *)> reply(Http::instance().network()->get(request), [](QNetworkReply *r) { r->deleteLater(); });

    QFile out(part);
    qint64 written = 0, total = 0, windowBytes = 0;
    qint64 windowStart = QDateTime::currentMSecsSinceEpoch();
    bool opened = false, failed = false;
    QString writeError;
    const QString id = item.id;
    QNetworkReply *r = reply.get();
    QObject::connect(r, &QNetworkReply::readyRead, this, [&, r] {
        if (!opened) {
            const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status < 200 || status >= 300) {
                failed = true;
                r->abort();
                return;
            }
            const bool resumed = status == 206;
            const qint64 start = resumed ? already : 0;
            if (!out.open(resumed ? QIODevice::Append : QIODevice::WriteOnly | QIODevice::Truncate)) {
                failed = true;
                r->abort();
                return;
            }
            written = start;
            total = start + std::max<qint64>(0, r->header(QNetworkRequest::ContentLengthHeader).toLongLong());
            opened = true;
        }
        const QByteArray chunk = r->readAll();
        // A full disk fails here: not a download "done" with holes in it.
        if (out.write(chunk) != chunk.size()) {
            writeError = out.errorString();
            r->abort();
            return;
        }
        written += chunk.size();
        windowBytes += chunk.size();
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - windowStart >= 1'000) {
            if (!stillWanted(id)) {
                r->abort();
                return;
            }
            setSpeed(id, windowBytes * 1000 / (now - windowStart));
            update(id, [&](DownloadItem &d) {
                d.bytes = written;
                d.total = total;
            });
            windowStart = now;
            windowBytes = 0;
        }
    });
    co_await r;
    out.close();
    if (!writeError.isEmpty()) throw HttpError(0, writeError);
    const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (failed || (status != 0 && (status < 200 || status >= 300))) throw HttpError(status, Strings::get("downloads_stream_responded", {status}));
    if (!stillWanted(id)) co_return;
    if (r->error() != QNetworkReply::NoError) throw HttpError(0, r->errorString());
    QFile::remove(target);
    QFile::rename(part, target);
    const qint64 size = QFileInfo(target).size();
    update(id, [&](DownloadItem &d) {
        d.status = Download::Status::Done;
        d.file = target;
        d.bytes = size;
        d.total = size;
        d.error.clear();
    });
    Q_EMIT finished(id);
}

QCoro::Task<void> Downloads::downloadTorrentPart(DownloadItem item)
{
    // The readers pull the file's beginning and everything from fromFraction on through rqbit's
    // stream (several at once, so more pieces are asked for in parallel); nothing else of the file
    // downloads. Then the file (with a hole in the middle) moves to the download folder.
    const TorrentStream torrent = co_await m_torrents->openForPartialDownload(item.stream);
    if (torrent.length <= 0) throw HttpError(0, Strings::get("downloads_failed"));
    const QList<ByteSpan> spans = PartialDownload::ranges(torrent.length, item.fromFraction);
    qint64 total = 0;
    for (const ByteSpan &s : spans) total += s.length();
    auto read = std::make_shared<qint64>(0);
    using Reply = std::unique_ptr<QNetworkReply, void (*)(QNetworkReply *)>;
    std::vector<Reply> readers;
    for (const ByteSpan &s : PartialDownload::split(spans, kPartReaders)) {
        QNetworkRequest request{QUrl(torrent.url)};
        request.setRawHeader("Range", "bytes=" + QByteArray::number(s.start) + "-" + QByteArray::number(s.end - 1));
        request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
        QNetworkReply *r = Http::instance().network()->get(request);
        // Reading is what downloads it: the data itself is dropped.
        connect(r, &QNetworkReply::readyRead, this, [r, read] { *read += r->readAll().size(); });
        readers.emplace_back(r, [](QNetworkReply *x) { x->deleteLater(); });
    }
    auto failed = [&] {
        return std::any_of(readers.begin(), readers.end(), [](const Reply &r) {
            return r->isFinished() && (r->error() != QNetworkReply::NoError || r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 206);
        });
    };
    bool stopped = false;
    while (std::any_of(readers.begin(), readers.end(), [](const Reply &r) { return r->isRunning(); })) {
        // Paused or removed, or one reader failing (which stops the others: the download fails).
        stopped = !stillWanted(item.id);
        if (stopped || failed()) {
            for (Reply &r : readers) r->abort();
            break;
        }
        try {
            const FileProgress p = co_await m_torrents->fileProgress(torrent.torrentId, torrent.fileIdx);
            setSpeed(item.id, p.downloadBps, p.peers);
        } catch (...) {
        }
        update(item.id, [&](DownloadItem &d) {
            d.bytes = std::min(*read, total);
            d.total = total;
        });
        co_await Async::sleep(1'000);
    }
    if (stopped) {
        co_await m_torrents->pause(torrent.torrentId);
        co_return;
    }
    for (const Reply &r : readers) {
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (r->error() != QNetworkReply::NoError || status != 206) throw HttpError(status, Strings::get("downloads_stream_responded", {status}));
    }
    const FileProgress p = co_await m_torrents->fileProgress(torrent.torrentId, torrent.fileIdx);
    if (p.file.isEmpty() || !QFileInfo(p.file).isFile()) throw HttpError(0, Strings::get("downloads_failed"));
    while (m_torrents->isStreaming(torrent.torrentId)) co_await Async::sleep(2'000);
    co_await m_torrents->forget(torrent.torrentId);
    const QString ext = QFileInfo(p.file).suffix().isEmpty() ? QStringLiteral("mkv") : QFileInfo(p.file).suffix();
    const QString target = dir() + "/" + safeName(item) + "." + ext;
    QFile::remove(target);
    // Same drive as the cache: a rename (rqbit's file is already sparse); another drive: only the saved parts.
    if (!QFile::rename(p.file, target)) {
        if (!copySpans(p.file, target, torrent.length, spans)) throw HttpError(0, Strings::get("downloads_failed"));
        QFile::remove(p.file);
    }
    update(item.id, [&](DownloadItem &d) {
        d.status = Download::Status::Done;
        d.file = target;
        d.bytes = d.total = total;
        d.error.clear();
    });
    Q_EMIT finished(item.id);
}

QCoro::Task<void> Downloads::downloadHttpPart(DownloadItem item)
{
    // The beginning, then from fromFraction to the end, into a sparse file of the full size.
    // Resumes the second part where it stopped. A server that ignores Range gets the whole file.
    const QString url = item.stream.url;
    if (url.isEmpty()) throw HttpError(0, Strings::get("downloads_no_link"));
    const QString part = partFile(item);
    QString ext = QFileInfo(item.stream.filename.isEmpty() ? url.section('?', 0, 0) : item.stream.filename).suffix();
    if (ext.size() < 2 || ext.size() > 4) ext = "mkv";
    const QString target = dir() + "/" + safeName(item) + "." + ext;
    const QString id = item.id;
    auto request = [&](qint64 from) {
        QNetworkRequest r{QUrl(url)};
        r.setRawHeader("User-Agent", Http::userAgent());
        for (auto it = item.stream.headers.begin(); it != item.stream.headers.end(); ++it) r.setRawHeader(it.key().toUtf8(), it.value().toString().toUtf8());
        r.setRawHeader("Range", "bytes=" + QByteArray::number(from) + "-");
        r.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
        r.setTransferTimeout(60'000);
        return r;
    };
    using Reply = std::unique_ptr<QNetworkReply, void (*)(QNetworkReply *)>;
    auto status = [](QNetworkReply *r) { return r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); };

    // The first answer says how big the file is (Content-Range), and starts the beginning.
    Reply first(Http::instance().network()->get(request(0)), [](QNetworkReply *r) { r->deleteLater(); });
    while (!first->isFinished() && status(first.get()) == 0) co_await Async::sleep(50);
    const qint64 size = QString::fromLatin1(first->rawHeader("Content-Range")).section('/', -1).toLongLong();
    if (status(first.get()) != 206 || size <= 0) {
        const int code = status(first.get());
        first->abort();
        if (code >= 200 && code < 300) {
            // No ranges: the whole file, the usual way.
            update(id, [](DownloadItem &d) {
                d.fromFraction = 0;
                d.fromMs = 0;
                d.bytes = d.total = 0;
            });
            QFile::remove(part);
            co_await downloadHttp(*get(id));
            co_return;
        }
        throw HttpError(code, Strings::get("downloads_stream_responded", {code}));
    }
    const QList<ByteSpan> spans = PartialDownload::ranges(size, item.fromFraction);
    const ByteSpan head = spans.size() > 1 ? spans.first() : ByteSpan{0, 0};
    const ByteSpan body = spans.last();
    const qint64 total = head.length() + body.length();
    // Where the last run got to: the beginning first, then the rest (only while the file is still there).
    const qint64 saved = QFileInfo(part).exists() ? get(id)->bytes : 0;
    const bool headDone = saved >= head.end;
    const qint64 bodyFrom = body.start + (headDone ? std::clamp<qint64>(saved - head.end, 0, body.length()) : 0);
    qint64 written = headDone ? std::min(saved, total) : 0;

    QFile out(part);
    if (!openSparse(out) || !out.resize(size)) throw HttpError(0, out.errorString());
    qint64 windowBytes = 0, windowStart = QDateTime::currentMSecsSinceEpoch();
    bool stopped = false;
    /** Writes [r]'s body from [offset] until [end]. */
    auto copy = [&](QNetworkReply *r, qint64 offset, qint64 end) -> QCoro::Task<void> {
        qint64 at = offset;
        auto drain = [&] {
            while (at < end && r->bytesAvailable() > 0) {
                const QByteArray chunk = r->read(std::min<qint64>(1 << 20, end - at));
                // A full disk fails here: not a download "done" with holes in it.
                if (!out.seek(at) || out.write(chunk) != chunk.size()) throw HttpError(0, out.errorString());
                at += chunk.size();
                written += chunk.size();
                windowBytes += chunk.size();
            }
        };
        while (at < end && !stopped) {
            drain();
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (now - windowStart >= 1'000) {
                stopped = !stillWanted(id);
                setSpeed(id, windowBytes * 1000 / (now - windowStart));
                update(id, [&](DownloadItem &d) {
                    d.bytes = written;
                    d.total = total;
                });
                windowStart = now;
                windowBytes = 0;
            }
            if (at >= end || stopped) break;
            if (r->isFinished() && r->bytesAvailable() == 0) throw HttpError(0, r->error() != QNetworkReply::NoError ? r->errorString() : Strings::get("downloads_failed"));
            co_await Async::sleep(50);
        }
        r->abort();
    };
    if (!headDone) co_await copy(first.get(), head.start, head.end);
    first->abort();
    if (!stopped) {
        update(id, [&](DownloadItem &d) { d.bytes = written; });
        Reply rest(Http::instance().network()->get(request(bodyFrom)), [](QNetworkReply *r) { r->deleteLater(); });
        while (!rest->isFinished() && status(rest.get()) == 0) co_await Async::sleep(50);
        if (status(rest.get()) != 206) throw HttpError(status(rest.get()), Strings::get("downloads_stream_responded", {status(rest.get())}));
        co_await copy(rest.get(), bodyFrom, body.end);
    }
    out.close();
    if (stopped || !stillWanted(id)) co_return;
    QFile::remove(target);
    QFile::rename(part, target);
    update(id, [&](DownloadItem &d) {
        d.status = Download::Status::Done;
        d.file = target;
        d.bytes = d.total = total;
        d.error.clear();
    });
    Q_EMIT finished(id);
}

QCoro::Task<bool> AutoDownloads::downloadRest(ProgressEntry entry)
{
    if (const auto existing = m_downloads->get(entry.key); existing && existing->status != Download::Status::Failed) co_return true;
    std::optional<SavedStream> stream;
    if (SharedStream::shareable(entry.lastStream) && entry.lastStream->playable(m_torrents->available())) stream = entry.lastStream;
    if (!stream && !entry.imdbId.isEmpty()) {
        const bool episode = entry.season.isValid() && entry.episode.isValid();
        const QString stremioId = episode ? QStringLiteral("%1:%2:%3").arg(entry.imdbId).arg(entry.season.toInt()).arg(entry.episode.toInt()) : entry.imdbId;
        stream = co_await bestStream(entry.type, stremioId, std::nullopt);
    }
    if (!stream) co_return false;
    const auto [fromFraction, fromMs] = PartialDownload::restFrom(entry);
    DownloadItem item;
    item.id = entry.key;
    item.type = entry.type;
    item.tmdbId = entry.tmdbId;
    item.imdbId = entry.imdbId;
    item.season = entry.season;
    item.episode = entry.episode;
    item.title = entry.title;
    item.episodeTitle = entry.episodeTitle;
    item.poster = entry.poster;
    item.backdrop = entry.backdrop;
    item.still = entry.still;
    item.stream = *stream;
    item.fromFraction = fromFraction;
    item.fromMs = fromMs;
    m_downloads->add(item);
    co_return true;
}

QCoro::Task<std::optional<SavedStream>> AutoDownloads::bestStream(Media::Type type, QString stremioId, std::optional<SavedStream> previous)
{
    struct Gather
    {
        QList<StreamOption> found;
        bool done = false;
    };
    auto gather = std::make_shared<Gather>();
    auto cancelled = std::make_shared<bool>(false);
    m_addons->streams(Media::stremio(type), stremioId, [gather](const AddonStreams &s) {
        if (s.state == AddonStreams::State::Loaded) gather->found += s.streams;
    }, [gather] { gather->done = true; }, cancelled);
    const qint64 until = QDateTime::currentMSecsSinceEpoch() + 25'000;
    while (!gather->done && QDateTime::currentMSecsSinceEpoch() < until) co_await Async::sleep(200);
    *cancelled = true;
    const auto best = StreamRules::pick(gather->found, m_settings->current(), m_torrents->available(), previous);
    if (!best) co_return std::nullopt;
    co_return best->saved;
}

QCoro::Task<AutoDownloads::SeasonResult> AutoDownloads::downloadSeason(Details details, QList<Episode> episodes, std::optional<SavedStream> previous)
{
    SeasonResult result;
    if (details.imdbId.isEmpty()) {
        result.missing = int(episodes.size());
        co_return result;
    }
    QList<Episode> released;
    for (const Episode &e : episodes)
        if (e.released()) released.append(e);
    std::sort(released.begin(), released.end(), [](const Episode &a, const Episode &b) { return a.number < b.number; });
    auto last = previous;
    for (const Episode &ep : released) {
        const QString key = ProgressEntry::makeKey(Media::Type::Tv, details.item.id, ep.season, ep.number);
        if (const auto existing = m_downloads->get(key); existing && existing->status != Download::Status::Failed) continue;
        const auto stream = co_await bestStream(Media::Type::Tv, QStringLiteral("%1:%2:%3").arg(details.imdbId).arg(ep.season).arg(ep.number), last);
        if (!stream) {
            ++result.missing;
            continue;
        }
        last = stream;
        DownloadItem item;
        item.id = key;
        item.type = Media::Type::Tv;
        item.tmdbId = details.item.id;
        item.imdbId = details.imdbId;
        item.season = ep.season;
        item.episode = ep.number;
        item.title = details.item.title;
        item.episodeTitle = ep.name;
        item.poster = details.item.posterPath;
        item.backdrop = details.item.backdropPath;
        item.still = ep.stillPath;
        item.stream = *stream;
        m_downloads->add(item);
        ++result.queued;
    }
    co_return result;
}

void AutoDownloads::episodeFinished(const PlaybackRequest &request)
{
    if (!m_settings->current().smartDownloads || !request.isLocal() || request.type != Media::Type::Tv) return;
    if (!request.season.isValid() || !request.episode.isValid()) return;
    const auto watched = m_downloads->get(request.progressKey());
    if (!watched) return;
    const DownloadItem done = *watched;
    Async::launch([this, request, done]() -> QCoro::Task<void> {
        std::optional<Episode> next;
        try {
            next = co_await nextEpisode(request.tmdbId, request.season.toInt(), request.episode.toInt());
        } catch (...) {
        }
        if (!request.imdbId.isEmpty() && next && next->released()) {
            const QString key = ProgressEntry::makeKey(Media::Type::Tv, request.tmdbId, next->season, next->number);
            if (!m_downloads->get(key)) {
                const auto stream = co_await bestStream(Media::Type::Tv, QStringLiteral("%1:%2:%3").arg(request.imdbId).arg(next->season).arg(next->number), done.stream);
                if (stream) {
                    DownloadItem item = done;
                    item.id = key;
                    item.season = next->season;
                    item.episode = next->number;
                    item.episodeTitle = next->name;
                    item.still = next->stillPath;
                    item.stream = *stream;
                    item.status = Download::Status::Queued;
                    item.bytes = item.total = 0;
                    item.file.clear();
                    item.error.clear();
                    item.subtitles.clear();
                    item.fromFraction = 0;
                    item.fromMs = 0;
                    m_downloads->add(item);
                }
            }
        }
        // Windows can't delete a file the player still has open: once it is closed, it goes.
        co_await Async::sleep(3'000);
        m_downloads->remove(done.id);
    });
}

QCoro::Task<std::optional<Episode>> AutoDownloads::nextEpisode(int tmdbId, int season, int episode)
{
    for (const Episode &e : co_await m_meta->season(tmdbId, season))
        if (e.number == episode + 1) co_return e;
    const Details details = co_await m_meta->details(Media::Type::Tv, tmdbId);
    for (const SeasonInfo &s : details.seasons)
        if (s.number > season) {
            const QList<Episode> eps = co_await m_meta->season(tmdbId, s.number);
            if (!eps.isEmpty()) co_return eps.first();
            co_return std::nullopt;
        }
    co_return std::nullopt;
}
