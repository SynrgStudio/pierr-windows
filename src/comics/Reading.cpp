#include "Reading.h"

#include "ComicImages.h"
#include "Native.h"
#include "Registry.h"

#include <QDateTime>
#include <QGuiApplication>
#include <QWindow>
#include <QtConcurrentRun>
#include <QDir>
#include <QUrl>
#include <QJsonObject>
#include <QSet>
#include <QUuid>

#include <algorithm>

PIERR_REGISTER(Json::registerGadget<ReadingProgress>(); Json::registerGadget<ReaderServer>(); Json::registerGadget<FollowedSeries>(); Json::registerGadget<TrackedSeries>());

ReadingRepository::ReadingRepository(QObject *parent) : QObject(parent), m_store(QStringLiteral("reader.json"), ReaderData{}, this)
{
    connect(&m_store, &StoreBase::changed, this, &ReadingRepository::changed);
    // The servers' pictures are fetched on the image threads: they get the sign-ins from here.
    auto shareAuth = [this] {
        for (const ReaderServer &s : m_store.value().servers) ComicImages::setAuth(s.id, authHeaders(s.id).value(0).second);
    };
    shareAuth();
    connect(&m_store, &StoreBase::changed, this, shareAuth);
}

void ReadingRepository::addFolder(const QString &path)
{
    const QString folder = QDir::toNativeSeparators(QDir::cleanPath(path));
    if (folder.isEmpty() || m_store.value().folders.contains(folder, Qt::CaseInsensitive)) return;
    m_store.update([&](ReaderData &d) { d.folders.append(folder); });
}

void ReadingRepository::removeFolder(const QString &path)
{
    m_store.update([&](ReaderData &d) { d.folders.removeIf([&](const QString &f) { return f.compare(path, Qt::CaseInsensitive) == 0; }); });
}

void ReadingRepository::chooseFolder()
{
    QWindow *window = QGuiApplication::focusWindow();
    if (!window && !QGuiApplication::topLevelWindows().isEmpty()) window = QGuiApplication::topLevelWindows().first();
    const quintptr owner = window ? window->winId() : 0;
    QtConcurrent::run([owner] { return Native::choosePath(Native::PathDialog::Folder, owner); }).then(this, [this](const QString &path) {
        if (!path.isEmpty()) addFolder(path);
    });
}

std::optional<ReadingProgress> ReadingRepository::get(const QString &key) const
{
    const auto &map = m_store.value().progress;
    const auto it = map.constFind(key);
    if (it == map.constEnd()) return std::nullopt;
    return *it;
}

QVariantMap ReadingRepository::progressOf(const QString &key) const
{
    const auto p = get(key);
    return p ? Json::toMap(*p) : QVariantMap{};
}

void ReadingRepository::save(const ReadingProgress &progress)
{
    const bool finished = progress.read && !get(progress.key).value_or(ReadingProgress{}).read;
    ReadingProgress p = progress;
    p.updatedAt = QDateTime::currentMSecsSinceEpoch();
    p.dismissed = false;
    m_store.update([&](ReaderData &d) {
        // Reading a chapter brings its series back to "Continue reading".
        for (ReadingProgress &other : d.progress)
            if (other.series == p.series) other.dismissed = false;
        d.progress.insert(p.key, p);
    });
    if (finished) Q_EMIT chapterFinished(p);
}

void ReadingRepository::setRead(const QVariantMap &chapter, bool read)
{
    ReadingProgress p = get(chapter.value("key").toString()).value_or(Json::fromObject<ReadingProgress>(QJsonObject::fromVariantMap(chapter)));
    if (p.key.isEmpty()) return;
    const bool finished = read && !p.read;
    p.read = read;
    if (!read) p.page = 0, p.offset = 0;
    m_store.update([&](ReaderData &d) { d.progress.insert(p.key, p); });
    if (finished) Q_EMIT chapterFinished(p);
}

std::optional<TrackedSeries> ReadingRepository::trackOf(const QString &series) const
{
    for (const TrackedSeries &t : m_store.value().tracks)
        if (t.series == series) return t;
    return std::nullopt;
}

void ReadingRepository::setTrack(const TrackedSeries &track)
{
    m_store.update([&](ReaderData &d) {
        d.tracks.removeIf([&](const TrackedSeries &t) { return t.series == track.series; });
        d.tracks.append(track);
    });
}

void ReadingRepository::removeTrack(const QString &series)
{
    m_store.update([&](ReaderData &d) { d.tracks.removeIf([&](const TrackedSeries &t) { return t.series == series; }); });
}

void ReadingRepository::dismiss(const QString &series)
{
    m_store.update([&](ReaderData &d) {
        for (ReadingProgress &p : d.progress)
            if (p.series == series) p.dismissed = true;
    });
}

QList<ReadingProgress> ReadingRepository::continueReading() const
{
    QMap<QString, ReadingProgress> newest;
    for (const ReadingProgress &p : m_store.value().progress) {
        if (p.dismissed) continue;
        auto it = newest.find(p.series);
        if (it == newest.end() || it->updatedAt < p.updatedAt) newest.insert(p.series, p);
    }
    QList<ReadingProgress> out = newest.values();
    std::sort(out.begin(), out.end(), [](const auto &a, const auto &b) { return a.updatedAt > b.updatedAt; });
    return out.mid(0, 20);
}

QVariantList ReadingRepository::continueReadingQml() const { return Json::toList(continueReading()); }

void ReadingRepository::setMode(const QString &series, const QString &mode)
{
    m_store.update([&](ReaderData &d) {
        if (mode.isEmpty() || mode == QLatin1String("auto")) d.modes.remove(series);
        else d.modes.insert(series, mode);
    });
}

void ReadingRepository::setColumnWidth(int width)
{
    width = std::clamp(width, 360, 2400);
    if (width == columnWidth()) return;
    m_store.update([&](ReaderData &d) { d.columnWidth = width; });
}

QVariantList ReadingRepository::followsQml() const
{
    QList<FollowedSeries> list = m_store.value().follows;
    std::stable_sort(list.begin(), list.end(), [](const FollowedSeries &a, const FollowedSeries &b) {
        if ((a.fresh > 0) != (b.fresh > 0)) return a.fresh > 0;
        return a.title.localeAwareCompare(b.title) < 0;
    });
    QVariantList out;
    for (const FollowedSeries &f : list) {
        const auto s = server(f.serverId);
        out.append(QVariantMap{{"key", f.key}, {"serverId", f.serverId}, {"serverName", s ? s->name : QString()}, {"url", f.url},
                               {"title", f.title}, {"cover", ComicImages::remoteUrl(f.serverId, f.cover)}, {"fresh", f.fresh}});
    }
    return out;
}

bool ReadingRepository::isFollowed(const QString &key) const
{
    return std::any_of(follows().begin(), follows().end(), [&](const FollowedSeries &f) { return f.key == key; });
}

void ReadingRepository::follow(const FollowedSeries &series)
{
    if (isFollowed(series.key)) return;
    m_store.update([&](ReaderData &d) {
        FollowedSeries f = series;
        f.followedAt = QDateTime::currentMSecsSinceEpoch();
        d.follows.append(f);
    });
}

void ReadingRepository::unfollow(const QString &key)
{
    m_store.update([&](ReaderData &d) { d.follows.removeIf([&](const FollowedSeries &f) { return f.key == key; }); });
}

void ReadingRepository::markSeen(const QString &key)
{
    for (const FollowedSeries &f : follows())
        if (f.key == key && f.fresh == 0) return;
    m_store.update([&](ReaderData &d) {
        for (FollowedSeries &f : d.follows)
            if (f.key == key) f.fresh = 0;
    });
}

int ReadingRepository::updateChapters(const QString &key, const QStringList &chapters)
{
    int added = 0;
    m_store.update([&](ReaderData &d) {
        for (FollowedSeries &f : d.follows) {
            if (f.key != key) continue;
            f.checkedAt = QDateTime::currentMSecsSinceEpoch();
            const QSet<QString> known(f.known.begin(), f.known.end());
            for (const QString &id : chapters)
                if (!known.contains(id)) {
                    f.known.append(id);
                    ++added;
                }
            if (!f.primed) {
                f.primed = true;
                added = 0;
            }
            f.fresh += added;
        }
    });
    return added;
}

QVariantList ReadingRepository::serversQml() const
{
    QVariantList out;
    for (const ReaderServer &s : m_store.value().servers)
        out.append(QVariantMap{{"id", s.id}, {"kind", s.kind}, {"name", s.name}, {"url", s.url}, {"user", s.user}});
    return out;
}

std::optional<ReaderServer> ReadingRepository::server(const QString &id) const
{
    for (const ReaderServer &s : m_store.value().servers)
        if (s.id == id) return s;
    return std::nullopt;
}

QString ReadingRepository::addServer(const QVariantMap &map)
{
    ReaderServer s;
    s.id = QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    s.kind = map.value("kind").toString().isEmpty() ? QStringLiteral("opds") : map.value("kind").toString();
    s.url = map.value("url").toString().trimmed();
    if (!s.url.contains(QLatin1String("://"))) s.url.prepend(QLatin1String("http://"));
    s.name = map.value("name").toString().trimmed();
    if (s.name.isEmpty()) s.name = QUrl(s.url).host();
    s.user = map.value("user").toString().trimmed();
    s.password = map.value("password").toString();
    m_store.update([&](ReaderData &d) { d.servers.append(s); });
    return s.id;
}

void ReadingRepository::setLocalServer(const QString &url)
{
    const auto current = server(QStringLiteral("local"));
    if (current && current->url == url) return;
    m_store.update([&](ReaderData &d) {
        d.servers.removeIf([](const ReaderServer &s) { return s.id == QLatin1String("local"); });
        d.servers.prepend(ReaderServer{QStringLiteral("local"), QStringLiteral("suwayomi"), QStringLiteral("Suwayomi"), url, {}, {}});
    });
}

void ReadingRepository::removeServer(const QString &id)
{
    m_store.update([&](ReaderData &d) {
        d.servers.removeIf([&](const ReaderServer &s) { return s.id == id; });
        // What was read from it leaves "Continue reading" (the progress stays, for if it comes back).
        for (ReadingProgress &p : d.progress)
            if (p.source.value("server").toString() == id) p.dismissed = true;
    });
}

QList<QPair<QByteArray, QByteArray>> ReadingRepository::authHeaders(const QString &serverId) const
{
    const auto s = server(serverId);
    if (!s || (s->user.isEmpty() && s->password.isEmpty())) return {};
    return {{"Authorization", "Basic " + (s->user + ':' + s->password).toUtf8().toBase64()}};
}
