#include "EpisodeCalendar.h"

#include "AddonRepository.h"
#include "Metadata.h"
#include "Progress.h"
#include "Registry.h"
#include "StremioSync.h"
#include "Watchlist.h"

#include <QDateTime>
#include <QMap>

PIERR_REGISTER(Json::registerGadget<CalendarEpisode>());

namespace {
constexpr qint64 kDay = 24 * 3600'000LL;
constexpr qint64 kFollowWatched = 120 * kDay;
constexpr qint64 kRecent = 7 * kDay;
constexpr qint64 kUpcoming = 45 * kDay;
constexpr qint64 kStale = 3 * 3600'000LL;
}

QString CalendarEpisode::key() const { return ProgressEntry::makeKey(Media::Type::Tv, tmdbId, season, episode); }

EpisodeCalendar::EpisodeCalendar(AddonRepository *addons, Metadata *meta, ProgressRepository *progress, WatchlistRepository *watchlist, StremioSync *sync, QObject *parent)
    : QObject(parent), m_store(QStringLiteral("episodes.json")), m_addons(addons), m_meta(meta), m_progress(progress), m_watchlist(watchlist), m_sync(sync)
{
    connect(&m_store, &StoreBase::changed, this, &EpisodeCalendar::changed);
}

QList<EpisodeCalendar::Show> EpisodeCalendar::followed() const
{
    const qint64 since = QDateTime::currentMSecsSinceEpoch() - kFollowWatched;
    QList<Show> shows;
    auto find = [&](int id) { return std::find_if(shows.begin(), shows.end(), [id](const Show &s) { return s.tmdbId == id; }); };
    for (const WatchlistEntry &e : m_watchlist->entries())
        if (e.item.type == Media::Type::Tv) shows.append({e.item.id, e.imdbId, e.item.title, e.item.posterPath, e.item.backdropPath});
    QList<ProgressEntry> watched;
    for (const ProgressEntry &p : m_progress->all())
        if (p.type == Media::Type::Tv && p.updatedAt > since) watched.append(p);
    std::sort(watched.begin(), watched.end(), [](const ProgressEntry &a, const ProgressEntry &b) { return a.updatedAt > b.updatedAt; });
    for (const ProgressEntry &p : watched) {
        auto it = find(p.tmdbId);
        if (it == shows.end()) shows.append({p.tmdbId, p.imdbId, p.title, p.poster, p.backdrop});
        else if (it->imdbId.isEmpty() && !p.imdbId.isEmpty()) it->imdbId = p.imdbId;
    }
    return shows;
}

bool EpisodeCalendar::followsAny() const { return !followed().isEmpty(); }

void EpisodeCalendar::seed()
{
    if (m_store.value().lastCheck == 0) m_store.update([](CalendarData &d) { d.lastCheck = QDateTime::currentMSecsSinceEpoch(); });
}

void EpisodeCalendar::setMuted(int tmdbId, const QString &imdbId, bool muted)
{
    m_store.update([&](CalendarData &d) {
        d.muted.removeAll(tmdbId);
        if (muted) d.muted.append(tmdbId);
    });
    if (!imdbId.isEmpty()) m_sync->setNotify(imdbId, !muted);
}

void EpisodeCalendar::refreshIfStale()
{
    if (QDateTime::currentMSecsSinceEpoch() - m_store.value().updatedAt <= kStale) return;
    Async::launch([this]() -> QCoro::Task<void> { co_await refresh(false); });
}

QCoro::Task<QList<CalendarEpisode>> EpisodeCalendar::refresh(bool advance)
{
    auto guard = co_await m_lock.lock();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const QList<QList<CalendarEpisode>> perShow = co_await Async::mapLimited<QList<CalendarEpisode>>(followed(), 4, [this, now](Show show) {
        return Async::orDefault(episodesOf(show, now));
    });
    QList<CalendarEpisode> found;
    for (const auto &list : perShow) found += list;
    const CalendarData before = m_store.value();
    QList<CalendarEpisode> fresh;
    if (advance && before.lastCheck > 0)
        for (const CalendarEpisode &e : found) {
            const auto p = m_progress->get(e.key());
            if (e.airsAt > before.lastCheck && e.airsAt <= now && !before.muted.contains(e.tmdbId) && !(p && p->finished())) fresh.append(e);
        }
    QList<CalendarEpisode> recent, upcoming;
    for (const CalendarEpisode &e : found) {
        if (e.airsAt >= now - kRecent && e.airsAt <= now) recent.append(e);
        else if (e.airsAt > now && e.airsAt <= now + kUpcoming) upcoming.append(e);
    }
    std::sort(recent.begin(), recent.end(), [](const CalendarEpisode &a, const CalendarEpisode &b) { return a.airsAt > b.airsAt; });
    std::sort(upcoming.begin(), upcoming.end(), [](const CalendarEpisode &a, const CalendarEpisode &b) { return a.airsAt < b.airsAt; });
    m_store.update([&](CalendarData &d) {
        d.recent = recent;
        d.upcoming = upcoming;
        d.updatedAt = now;
        if (advance) d.lastCheck = now;
    });
    co_return fresh;
}

QCoro::Task<QList<CalendarEpisode>> EpisodeCalendar::episodesOf(Show show, qint64 now)
{
    QString imdb = show.imdbId;
    if (imdb.isEmpty()) imdb = (co_await m_meta->details(Media::Type::Tv, show.tmdbId)).imdbId;
    if (imdb.isEmpty()) co_return {};
    QList<SeriesVideo> window;
    for (const SeriesVideo &v : co_await m_addons->seriesVideos(imdb))
        if (v.season.value_or(0) > 0 && v.episode && v.released && *v.released >= now - kRecent && *v.released <= now + kUpcoming) window.append(v);
    if (window.isEmpty()) co_return {};
    // Names and pictures in the app's language: one request per season involved.
    QMap<int, QHash<int, Episode>> bySeason;
    for (const SeriesVideo &v : window) {
        if (bySeason.contains(*v.season)) continue;
        QHash<int, Episode> eps;
        for (const Episode &e : co_await Async::orDefault(m_meta->season(show.tmdbId, *v.season))) eps.insert(e.number, e);
        bySeason.insert(*v.season, eps);
    }
    QList<CalendarEpisode> out;
    for (const SeriesVideo &v : window) {
        const auto ep = bySeason.value(*v.season).value(*v.episode);
        CalendarEpisode c;
        c.tmdbId = show.tmdbId;
        c.imdbId = imdb;
        c.show = show.title;
        c.poster = show.poster;
        c.backdrop = show.backdrop;
        c.season = *v.season;
        c.episode = *v.episode;
        c.name = ep.name;
        c.still = ep.stillPath;
        c.airsAt = v.released.value_or(now);
        out.append(c);
    }
    co_return out;
}

QVariantList EpisodeCalendar::recentQml() const { return Json::toList(m_store.value().recent); }
QVariantList EpisodeCalendar::upcomingQml() const { return Json::toList(m_store.value().upcoming); }
