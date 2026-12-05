#include "StremioSync.h"

#include "AddonRepository.h"
#include "DeviceLink.h"
#include "Handoff.h"
#include "Json.h"
#include "Metadata.h"
#include "Settings.h"
#include "StremioAccount.h"
#include "Watchlist.h"
#include "WatchedBitfield.h"

#include <QDateTime>
#include <QJsonArray>
#include <QPointer>
#include <QTimeZone>

namespace {
constexpr int kMaxContinue = 30;
constexpr qint64 kSkewMs = 5'000;

QString iso(qint64 ms) { return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC).toString(Qt::ISODateWithMs); }
std::optional<qint64> timeOf(const QJsonValue &v)
{
    if (!v.isString()) return std::nullopt;
    const QDateTime t = QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
    if (!t.isValid()) return std::nullopt;
    return t.toMSecsSinceEpoch();
}
QString string(const QJsonObject &o, const char *name) { return o[name].isString() ? o[name].toString() : QString(); }
qint64 longOf(const QJsonObject &o, const char *name)
{
    const QJsonValue v = o[name];
    return v.isDouble() ? qint64(v.toDouble()) : 0;
}
bool boolOf(const QJsonObject &o, const char *name) { return o[name].toBool(false); }

QJsonObject with(QJsonObject base, const QJsonObject &changes)
{
    for (auto it = changes.begin(); it != changes.end(); ++it) base.insert(it.key(), it.value());
    return base;
}
}

/** A library item from the account. */
struct StremioSync::Remote
{
    QJsonObject raw;
    QString id;
    Media::Type type;
    bool removed, temp;
    std::optional<qint64> ctime;
    qint64 mtime;
    std::optional<qint64> lastWatched;
    qint64 timeOffset, duration;
    QString videoId;

    QString key() const { return Media::stremio(type) + ":" + id; }
    qint64 watchedAt() const { return lastWatched.value_or(mtime); }
    bool inLibrary() const { return !removed && !temp; }
    bool inContinueWatching() const { return (!removed || temp) && timeOffset > 0; }

    /** Season and episode from a video id like "tt0944947:1:2" (or "tmdb:1399:1:2"). */
    QPair<QVariant, QVariant> episode() const
    {
        if (type != Media::Type::Tv) return {};
        const QStringList parts = videoId.split(':');
        if (videoId.isEmpty() || parts.size() < 3) return {};
        bool ok1 = false, ok2 = false;
        const int s = parts[parts.size() - 2].toInt(&ok1);
        const int e = parts.last().toInt(&ok2);
        return {ok1 ? QVariant(s) : QVariant(), ok2 ? QVariant(e) : QVariant()};
    }

    static std::optional<Remote> parse(const QJsonObject &o)
    {
        const QString t = string(o, "type");
        Media::Type type;
        if (t == QLatin1String("movie")) type = Media::Type::Movie;
        else if (t == QLatin1String("series")) type = Media::Type::Tv;
        else return std::nullopt;
        const QString id = string(o, "_id");
        if (id.isEmpty()) return std::nullopt;
        const QJsonObject state = o["state"].toObject();
        return Remote{o, id, type, boolOf(o, "removed"), boolOf(o, "temp"), timeOf(o["_ctime"]), timeOf(o["_mtime"]).value_or(0),
            timeOf(state["lastWatched"]), longOf(state, "timeOffset"), longOf(state, "duration"), string(state, "video_id")};
    }
};

StremioSync::StremioSync(StremioAccount *account, AddonRepository *addons, SettingsRepository *settings, ProgressRepository *progress,
    WatchlistRepository *watchlist, Metadata *meta, QObject *parent)
    : QObject(parent), m_account(account), m_addons(addons), m_settings(settings), m_progress(progress), m_watchlist(watchlist), m_meta(meta)
{
}

bool StremioSync::signedIn() const { return !m_settings->current().stremioAuthKey.isEmpty(); }

void StremioSync::pullInBackground()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!signedIn() || now - m_lastPull < 60'000) return;
    m_lastPull = now;
    Async::launch([this]() -> QCoro::Task<void> { co_await pull(); });
}

QCoro::Task<StremioSync::Result> StremioSync::pull()
{
    auto guard = co_await m_pullLock.lock();
    m_syncing = true;
    Q_EMIT syncingChanged();
    m_lastPull = QDateTime::currentMSecsSinceEpoch();
    Result result;
    try {
        result = co_await doPull();
    } catch (...) {
        m_syncing = false;
        Q_EMIT syncingChanged();
        throw;
    }
    m_syncing = false;
    Q_EMIT syncingChanged();
    co_return result;
}

QCoro::Task<StremioSync::Result> StremioSync::doPull()
{
    QList<Remote> remote;
    const QList<QJsonObject> raw = co_await m_account->libraryGet();
    for (const QJsonObject &o : raw)
        if (auto r = Remote::parse(o)) remote.append(*r);
    auto shared = std::make_shared<QHash<QString, QPair<QString, SavedStream>>>(SharedStream::read(raw));
    QHash<QString, Remote> byKey;
    for (const Remote &r : remote) byKey.insert(r.key(), r);

    // Titles already known here need no lookup: their IMDb id is saved with them.
    auto known = std::make_shared<QHash<QString, MediaItem>>();
    for (const WatchlistEntry &e : m_watchlist->entries())
        if (!e.imdbId.isEmpty()) known->insert(Media::stremio(e.item.type) + ":" + e.imdbId, e.item);
    for (const ProgressEntry &p : m_progress->all()) {
        if (p.imdbId.isEmpty()) continue;
        const QString key = Media::stremio(p.type) + ":" + p.imdbId;
        if (known->contains(key)) continue;
        MediaItem item;
        item.id = p.tmdbId;
        item.type = p.type;
        item.title = p.title;
        item.posterPath = p.poster;
        item.backdropPath = p.backdrop;
        known->insert(key, item);
    }
    Metadata *meta = m_meta;
    auto resolve = [known, meta](Remote r) -> QCoro::Task<std::optional<MediaItem>> {
        if (auto it = known->constFind(r.key()); it != known->constEnd()) co_return *it;
        std::optional<MediaItem> item;
        try {
            item = co_await meta->itemByStremioId(r.type, r.id);
        } catch (...) {
        }
        if (item) known->insert(r.key(), *item);
        co_return item;
    };

    // 1. Continue watching: the newest titles in progress on any device.
    QList<Remote> inProgress;
    for (const Remote &r : remote)
        if (r.inContinueWatching()) inProgress.append(r);
    std::sort(inProgress.begin(), inProgress.end(), [](const Remote &a, const Remote &b) { return a.watchedAt() > b.watchedAt(); });
    inProgress = inProgress.mid(0, kMaxContinue);
    const QList<bool> merged = co_await Async::mapLimited<bool>(inProgress, 6, [this, resolve, shared](Remote r) -> QCoro::Task<bool> {
        const auto item = co_await resolve(r);
        if (!item) co_return false;
        // The source it was played with there (SharedStream), when it is for this video.
        std::optional<SavedStream> stream;
        if (auto it = shared->constFind(r.id); it != shared->constEnd() && it->first == (r.videoId.isEmpty() ? r.id : r.videoId)) stream = it->second;
        co_return co_await mergeProgress(r, *item, stream);
    });
    Result result;
    result.continueWatching = int(std::count(merged.begin(), merged.end(), true));

    // 2. Rewound elsewhere (finished, or removed from "continue watching"): drop it here too. Only
    // for items played somewhere (video_id set): adding a title to the library later also bumps
    // its time, and that must not wipe what was watched here.
    QHash<QString, QList<ProgressEntry>> started;
    for (const ProgressEntry &p : m_progress->all())
        if (!p.imdbId.isEmpty() && p.positionMs > 0 && !p.finished()) started[Media::stremio(p.type) + ":" + p.imdbId].append(p);
    for (auto it = started.begin(); it != started.end(); ++it) {
        auto r = byKey.constFind(it.key());
        if (r == byKey.constEnd()) continue;
        qint64 newest = 0;
        for (const ProgressEntry &p : it.value()) newest = std::max(newest, p.updatedAt);
        if (r->timeOffset == 0 && !r->videoId.isEmpty() && r->mtime > newest + kSkewMs)
            for (ProgressEntry p : it.value()) {
                p.positionMs = 0;
                p.updatedAt = r->mtime;
                m_progress->save(p);
            }
    }

    // 3. The list: bring in what was added elsewhere, drop what was removed later than we added it.
    const QList<WatchlistEntry> local = m_watchlist->entries();
    QHash<QString, WatchlistEntry> localByKey;
    for (const WatchlistEntry &e : local)
        if (!e.imdbId.isEmpty()) localByKey.insert(Media::stremio(e.item.type) + ":" + e.imdbId, e);
    QList<Remote> toAdd;
    for (const Remote &r : remote)
        if (r.inLibrary() && !localByKey.contains(r.key())) toAdd.append(r);
    WatchlistRepository *watchlist = m_watchlist;
    const QList<bool> added = co_await Async::mapLimited<bool>(toAdd, 6, [resolve, watchlist, local](Remote r) -> QCoro::Task<bool> {
        const auto item = co_await resolve(r);
        if (!item) co_return false;
        const QString imdb = r.id.startsWith(QLatin1String("tt")) ? r.id : QString();
        const bool have = std::any_of(local.begin(), local.end(), [&](const WatchlistEntry &e) { return e.item.type == item->type && e.item.id == item->id; });
        if (!have) {
            watchlist->add({*item, r.ctime.value_or(r.mtime), imdb});
            co_return true;
        }
        if (!imdb.isEmpty()) watchlist->setImdbId(item->type, item->id, imdb);
        co_return false;
    });
    result.added = int(std::count(added.begin(), added.end(), true));
    for (const Remote &r : remote) {
        if (!r.removed || r.temp) continue;
        auto entry = localByKey.constFind(r.key());
        if (entry != localByKey.constEnd() && r.mtime > entry->addedAt + kSkewMs) m_watchlist->remove(entry->item.type, entry->item.id);
    }

    // 4. Ours that the account does not have yet (added here while signed out, or before linking).
    QList<QJsonObject> toPush;
    for (const WatchlistEntry &e : m_watchlist->entries()) {
        QString imdb = e.imdbId;
        if (imdb.isEmpty()) {
            imdb = co_await imdbFor(e.item);
            if (imdb.isEmpty()) continue;
            m_watchlist->setImdbId(e.item.type, e.item.id, imdb);
        }
        auto r = byKey.constFind(Media::stremio(e.item.type) + ":" + imdb);
        if (r != byKey.constEnd() && (r->inLibrary() || r->mtime > e.addedAt)) continue;
        toPush.append(libraryEntry(r != byKey.constEnd() ? std::optional(r->raw) : std::nullopt, imdb, e.item.type, e.item.title, e.item.posterPath, true));
    }
    co_await m_account->libraryPut(toPush);

    // 5. The account's devices, and downloads sent to this one.
    if (m_devices) co_await m_devices->onLibrary(raw);
    co_return result;
}

QCoro::Task<bool> StremioSync::mergeProgress(Remote r, MediaItem item, std::optional<SavedStream> stream)
{
    if (r.duration <= 0) co_return false;
    const auto [season, episode] = r.episode();
    if (item.type == Media::Type::Tv && (!season.isValid() || !episode.isValid())) co_return false;
    const QString key = ProgressEntry::makeKey(item.type, item.id, season, episode);
    const auto local = m_progress->get(key);
    if (!Handoff::remoteIsNewer(local, r.watchedAt(), kSkewMs)) co_return false;
    std::optional<Episode> ep;
    if (season.isValid() && (!local || local->episodeTitle.isEmpty())) {
        try {
            for (const Episode &e : co_await m_meta->season(item.id, season.toInt()))
                if (e.number == episode.toInt()) ep = e;
        } catch (...) {
        }
    }
    ProgressEntry entry;
    if (local) entry = *local;
    else {
        entry.key = key;
        entry.type = item.type;
        entry.tmdbId = item.id;
        entry.season = season;
        entry.episode = episode;
        entry.title = item.title;
        entry.poster = item.posterPath;
        entry.backdrop = item.backdropPath;
    }
    if (entry.episodeTitle.isEmpty() && ep) entry.episodeTitle = ep->name;
    if (entry.still.isEmpty() && ep) entry.still = ep->stillPath;
    if (entry.imdbId.isEmpty() && r.id.startsWith(QLatin1String("tt"))) entry.imdbId = r.id;
    Handoff::takeRemote(entry, r.timeOffset, r.duration, r.watchedAt());
    if (stream) entry.lastStream = stream;
    m_progress->save(entry);
    co_return true;
}

QCoro::Task<bool> StremioSync::pullIfChanged()
{
    if (!signedIn()) co_return false;
    std::optional<qint64> newest;
    try {
        newest = co_await m_account->libraryNewestChange();
    } catch (...) {
    }
    if (newest && *newest <= m_settings->current().libraryChangeSeen) co_return false;
    co_await pull();
    if (newest) m_settings->update([&](Settings &s) { s.libraryChangeSeen = *newest; });
    co_return true;
}

void StremioSync::progressChanged(const ProgressEntry &entry, bool immediate)
{
    if (!signedIn() || entry.imdbId.isEmpty()) return;
    const QString key = Media::stremio(entry.type) + ":" + entry.imdbId;
    if (QTimer *old = m_pendingProgress.take(key)) old->deleteLater();
    if (immediate) {
        Async::launch([this, entry]() -> QCoro::Task<void> { co_await pushProgress(entry, entry.imdbId); });
        return;
    }
    auto timer = new QTimer(this);
    timer->setSingleShot(true);
    timer->setInterval(1'500);
    m_pendingProgress.insert(key, timer);
    connect(timer, &QTimer::timeout, this, [this, key, timer, entry] {
        m_pendingProgress.remove(key);
        timer->deleteLater();
        Async::launch([this, entry]() -> QCoro::Task<void> { co_await pushProgress(entry, entry.imdbId); });
    });
    timer->start();
}

void StremioSync::dismissed(const ProgressEntry &entry)
{
    if (!signedIn() || entry.imdbId.isEmpty()) return;
    if (QTimer *old = m_pendingProgress.take(Media::stremio(entry.type) + ":" + entry.imdbId)) old->deleteLater();
    const QString imdb = entry.imdbId;
    Async::launch([this, imdb]() -> QCoro::Task<void> {
        const QList<QJsonObject> items = co_await m_account->libraryGet({imdb});
        if (items.isEmpty() || !items.first()["state"].isObject()) co_return;
        QJsonObject existing = items.first();
        QJsonObject state = existing["state"].toObject();
        state.insert("timeOffset", 0);
        existing.insert("state", state);
        existing.insert("_mtime", iso(QDateTime::currentMSecsSinceEpoch()));
        co_await m_account->libraryPut({existing});
    });
}

void StremioSync::watchlistChanged(const MediaItem &item, const QString &imdbId, bool added)
{
    if (!signedIn()) return;
    Async::launch([this, item, imdbId, added]() -> QCoro::Task<void> {
        const QString imdb = !imdbId.isEmpty() ? imdbId : co_await imdbFor(item);
        if (imdb.isEmpty()) co_return;
        const QList<QJsonObject> items = co_await m_account->libraryGet({imdb});
        if (!added && items.isEmpty()) co_return;
        co_await m_account->libraryPut({libraryEntry(items.isEmpty() ? std::nullopt : std::optional(items.first()), imdb, item.type, item.title, item.posterPath, added)});
    });
}

QCoro::Task<std::optional<StremioSync::RemoteWatched>> StremioSync::remoteWatched(Media::Type type, QString imdb)
{
    if (!signedIn()) co_return std::nullopt;
    const QList<QJsonObject> items = co_await m_account->libraryGet({imdb});
    if (items.isEmpty() || !items.first()["state"].isObject()) co_return RemoteWatched{};
    const QJsonObject state = items.first()["state"].toObject();
    if (type == Media::Type::Movie) co_return RemoteWatched{longOf(state, "timesWatched") > 0 || longOf(state, "flaggedWatched") > 0, {}};
    const QString serialized = string(state, "watched");
    if (serialized.isEmpty()) co_return RemoteWatched{};
    QStringList ids;
    for (const SeriesVideo &v : co_await m_addons->seriesVideos(imdb)) ids.append(v.id);
    co_return RemoteWatched{false, WatchedBitfield::parse(serialized, ids).watched()};
}

void StremioSync::setWatched(Media::Type type, const QString &imdb, const QString &title, const QString &poster, const QStringList &videoIds, bool watched, bool advance)
{
    if (!signedIn()) return;
    Async::launch([=, this]() -> QCoro::Task<void> {
        auto guard = co_await m_marksLock.lock();
        co_await applyWatched(type, imdb, title, poster, videoIds, watched, advance);
    });
}

void StremioSync::setNotify(const QString &imdb, bool notify)
{
    if (!signedIn()) return;
    Async::launch([this, imdb, notify]() -> QCoro::Task<void> {
        auto guard = co_await m_marksLock.lock();
        const QList<QJsonObject> items = co_await m_account->libraryGet({imdb});
        if (items.isEmpty() || !items.first()["state"].isObject()) co_return;
        QJsonObject existing = items.first();
        QJsonObject state = existing["state"].toObject();
        state.insert("noNotif", !notify);
        existing.insert("state", state);
        existing.insert("_mtime", iso(QDateTime::currentMSecsSinceEpoch()));
        co_await m_account->libraryPut({existing});
    });
}

QCoro::Task<void> StremioSync::applyWatched(Media::Type type, QString imdb, QString title, QString poster, QStringList videoIds, bool watched, bool advance)
{
    const QList<QJsonObject> items = co_await m_account->libraryGet({imdb});
    QJsonObject base = items.isEmpty() ? newItem(imdb, type, title, poster) : items.first();
    const QJsonObject state = base["state"].toObject();
    const QString now = iso(QDateTime::currentMSecsSinceEpoch());
    QJsonObject changes;
    if (type == Media::Type::Movie) {
        const bool already = longOf(state, "timesWatched") > 0 || longOf(state, "flaggedWatched") > 0;
        if (watched) {
            if (!already) changes.insert("timesWatched", QJsonValue(longOf(state, "timesWatched") + 1));
            changes.insert("flaggedWatched", 1);
            changes.insert("lastWatched", now);
            if (advance) changes.insert("timeOffset", 0);
        } else {
            changes.insert("timesWatched", 0);
            changes.insert("flaggedWatched", 0);
        }
    } else {
        const QList<SeriesVideo> videos = co_await m_addons->seriesVideos(imdb);
        QStringList ids;
        for (const SeriesVideo &v : videos) ids.append(v.id);
        WatchedBitfield bits = WatchedBitfield::parse(string(state, "watched"), ids);
        for (const QString &id : videoIds) bits.set(id, watched);
        changes.insert("watched", bits.serialize());
        const QString current = string(state, "video_id");
        if (watched && advance && !current.isEmpty() && videoIds.contains(current)) {
            const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
            std::optional<SeriesVideo> next;
            bool after = false;
            for (const SeriesVideo &v : videos) {
                if (!after) {
                    after = v.id == current;
                    continue;
                }
                if (v.season.value_or(-1) != 0 && !bits.get(v.id) && v.released.value_or(0) <= nowMs) {
                    next = v;
                    break;
                }
            }
            if (next) {
                // Like Stremio: "continue watching" moves on to the next episode, from the start.
                changes.insert("video_id", next->id);
                changes.insert("timeOffset", 1);
                changes.insert("overallTimeWatched", QJsonValue(longOf(state, "overallTimeWatched") + longOf(state, "timeWatched")));
                changes.insert("timeWatched", 0);
                changes.insert("flaggedWatched", 0);
            } else {
                changes.insert("timeOffset", 0);
            }
        }
    }
    base.insert("state", with(state, changes));
    base.insert("_mtime", now);
    co_await m_account->libraryPut({base});
}

QCoro::Task<QString> StremioSync::imdbFor(MediaItem item)
{
    try {
        co_return (co_await m_meta->details(item.type, item.id)).imdbId;
    } catch (...) {
        co_return QString();
    }
}

QCoro::Task<void> StremioSync::pushProgress(ProgressEntry entry, QString imdb)
{
    const QList<QJsonObject> items = co_await m_account->libraryGet({imdb});
    QJsonObject base = items.isEmpty() ? newItem(imdb, entry.type, entry.title, entry.poster) : items.first();
    const QJsonObject state = base["state"].toObject();
    const bool episode = entry.season.isValid() && entry.episode.isValid();
    const QString videoId = episode ? QStringLiteral("%1:%2:%3").arg(imdb).arg(entry.season.toInt()).arg(entry.episode.toInt()) : imdb;
    const bool sameVideo = string(state, "video_id") == videoId;
    const qint64 prevOffset = longOf(state, "timeOffset");
    const qint64 delta = sameVideo ? std::max<qint64>(0, entry.positionMs - prevOffset) : entry.positionMs;
    const bool justFinished = entry.finished() && (prevOffset > 0 || !sameVideo);
    // A finished episode also gets its "watched" bit, as Stremio does when an episode ends.
    QString watchedBits;
    if (entry.finished() && episode) {
        try {
            QStringList ids;
            for (const SeriesVideo &v : co_await m_addons->seriesVideos(imdb)) ids.append(v.id);
            WatchedBitfield bits = WatchedBitfield::parse(string(state, "watched"), ids);
            bits.set(videoId, true);
            watchedBits = bits.serialize();
        } catch (...) {
        }
    }
    const QString now = iso(QDateTime::currentMSecsSinceEpoch());
    QJsonObject changes{
        // When it was watched here, not when it was sent: the next pull must see it as ours, not as
        // something newer left on another device (ProgressEntry::elsewhere).
        {"lastWatched", iso(entry.updatedAt)},
        // Finished: back to 0, which is also how Stremio takes it out of "continue watching".
        {"timeOffset", QJsonValue(entry.finished() ? 0 : entry.positionMs)},
        {"duration", QJsonValue(entry.durationMs)},
        {"video_id", videoId},
        {"timeWatched", QJsonValue(sameVideo ? longOf(state, "timeWatched") + delta : delta)},
        {"overallTimeWatched", QJsonValue(longOf(state, "overallTimeWatched") + delta)},
    };
    if (justFinished) {
        changes.insert("timesWatched", QJsonValue(longOf(state, "timesWatched") + 1));
        if (entry.type == Media::Type::Movie) changes.insert("flaggedWatched", 1);
    }
    if (!watchedBits.isEmpty()) changes.insert("watched", watchedBits);
    base.insert("state", with(state, changes));
    base.insert("_mtime", now);
    QList<QJsonObject> put{base};
    // The source goes along (SharedStream), so another device resumes with the same one.
    if (!entry.finished() && SharedStream::shareable(entry.lastStream)) put.append(SharedStream::item(imdb, videoId, *entry.lastStream, now));
    co_await m_account->libraryPut(put);
}

QJsonObject StremioSync::libraryEntry(const std::optional<QJsonObject> &existing, const QString &imdb, Media::Type type, const QString &title, const QString &poster, bool inLibrary)
{
    QJsonObject base = existing ? *existing : newItem(imdb, type, title, poster);
    if (inLibrary) {
        base.insert("removed", false);
        base.insert("temp", false);
    } else {
        base.insert("removed", true);
    }
    base.insert("_mtime", iso(QDateTime::currentMSecsSinceEpoch()));
    return base;
}

QJsonObject StremioSync::newItem(const QString &imdb, Media::Type type, const QString &title, const QString &poster)
{
    const QString now = iso(QDateTime::currentMSecsSinceEpoch());
    const QString posterUrl = Img::poster(poster, "w500");
    return {
        {"_id", imdb},
        {"name", title},
        {"type", Media::stremio(type)},
        {"poster", posterUrl.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(posterUrl)},
        {"posterShape", "poster"},
        {"removed", true},
        {"temp", true},
        {"_ctime", now},
        {"_mtime", now},
        {"state", QJsonObject{
            {"lastWatched", now}, {"timeWatched", 0}, {"timeOffset", 0}, {"overallTimeWatched", 0}, {"timesWatched", 0},
            {"flaggedWatched", 0}, {"duration", 0}, {"video_id", QJsonValue::Null}, {"noNotif", false},
        }},
        {"behaviorHints", QJsonObject{{"defaultVideoId", QJsonValue::Null}, {"featuredVideoId", QJsonValue::Null}, {"hasScheduledVideos", false}}},
    };
}

void WatchedMarks::set(const MarkTitle &title, const QList<MarkVideo> &videos, bool watched)
{
    if (videos.isEmpty()) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int i = 0; i < videos.size(); ++i) {
        const MarkVideo &v = videos[i];
        const QString key = ProgressEntry::makeKey(title.type, title.tmdbId, v.season, v.episode);
        const auto existing = m_progress->get(key);
        if (watched) {
            int minutes = (v.runtimeMin.isValid() ? v.runtimeMin : title.runtimeMin).toInt();
            if (minutes <= 0) minutes = 1;
            const qint64 duration = existing && existing->durationMs > 0 ? existing->durationMs : minutes * 60'000LL;
            ProgressEntry entry;
            if (existing) entry = *existing;
            else {
                entry.key = key;
                entry.type = title.type;
                entry.tmdbId = title.tmdbId;
                entry.season = v.season;
                entry.episode = v.episode;
                entry.title = title.title;
                entry.episodeTitle = v.name;
                entry.poster = title.poster;
                entry.backdrop = title.backdrop;
                entry.still = v.still;
                entry.imdbId = title.imdbId;
            }
            // In order, so the last one marked counts as the latest ("Next episode" follows it).
            entry.positionMs = duration;
            entry.durationMs = duration;
            entry.updatedAt = now + i;
            if (entry.imdbId.isEmpty()) entry.imdbId = title.imdbId;
            m_progress->save(entry);
        } else if (existing && existing->finished()) {
            m_progress->removeKey(key);
        }
    }
    m_progress->flush();
    if (title.imdbId.isEmpty()) return;
    QStringList ids;
    for (const MarkVideo &v : videos)
        ids.append(v.season.isValid() && v.episode.isValid() ? QStringLiteral("%1:%2:%3").arg(title.imdbId).arg(v.season.toInt()).arg(v.episode.toInt()) : title.imdbId);
    m_sync->setWatched(title.type, title.imdbId, title.title, title.poster, ids, watched);
}
