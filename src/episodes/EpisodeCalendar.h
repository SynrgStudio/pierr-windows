#pragma once

#include "Async.h"
#include "JsonStore.h"
#include "Models.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

#include <QCoro/QCoroTask>

class AddonRepository;
class Metadata;
class ProgressRepository;
class WatchlistRepository;
class StremioSync;

struct CalendarEpisode
{
    Q_GADGET
    Q_PROPERTY(int tmdbId MEMBER tmdbId)
    Q_PROPERTY(QString imdbId MEMBER imdbId)
    Q_PROPERTY(QString show MEMBER show)
    Q_PROPERTY(QString poster MEMBER poster)
    Q_PROPERTY(QString backdrop MEMBER backdrop)
    Q_PROPERTY(int season MEMBER season)
    Q_PROPERTY(int episode MEMBER episode)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString still MEMBER still)
    Q_PROPERTY(qint64 airsAt MEMBER airsAt)
    Q_PROPERTY(QString key READ key STORED false)
public:
    bool operator==(const CalendarEpisode &) const = default;
    int tmdbId = 0;
    QString imdbId;
    QString show;
    QString poster;
    QString backdrop;
    int season = 0;
    int episode = 0;
    QString name;
    QString still;
    /** When it comes out (epoch ms), as the metadata addon lists it. */
    qint64 airsAt = 0;
    QString key() const;
};

struct CalendarData
{
    Q_GADGET
    Q_PROPERTY(qint64 lastCheck MEMBER lastCheck)
    Q_PROPERTY(qint64 updatedAt MEMBER updatedAt)
    Q_PROPERTY(QList<CalendarEpisode> recent MEMBER recent)
    Q_PROPERTY(QList<CalendarEpisode> upcoming MEMBER upcoming)
    Q_PROPERTY(QList<int> muted MEMBER muted)
public:
    bool operator==(const CalendarData &) const = default;
    /** Last background check: episodes out since then are new. 0 until the first one. */
    qint64 lastCheck = 0;
    qint64 updatedAt = 0;
    /** Out in the last week. */
    QList<CalendarEpisode> recent;
    /** Coming in the next weeks. */
    QList<CalendarEpisode> upcoming;
    /** Series (TMDB ids) whose new episodes should not be announced. */
    QList<int> muted;
};

/**
 * New and upcoming episodes of the series the user follows (in "My list" or watched lately):
 * dates from the same metadata addon Stremio uses (usually Cinemeta), names in the app's language
 * from TMDB (episodes.json).
 */
class EpisodeCalendar : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QVariantList recent READ recentQml NOTIFY changed)
    Q_PROPERTY(QVariantList upcoming READ upcomingQml NOTIFY changed)
public:
    EpisodeCalendar(AddonRepository *addons, Metadata *meta, ProgressRepository *progress, WatchlistRepository *watchlist, StremioSync *sync, QObject *parent = nullptr);

    const CalendarData &data() const { return m_store.value(); }
    bool followsAny() const;
    bool isMuted(int tmdbId) const { return m_store.value().muted.contains(tmdbId); }
    /** The first time alerts run: count from now, so nothing old shows up as new. */
    void seed();
    void setMuted(int tmdbId, const QString &imdbId, bool muted);
    /** For the screen: refresh when the list is a few hours old. */
    Q_INVOKABLE void refreshIfStale();
    /** Looks every followed series up again; with [advance] it also moves lastCheck and returns
     *  what came out since the previous check and is not watched. */
    QCoro::Task<QList<CalendarEpisode>> refresh(bool advance);

    QVariantList recentQml() const;
    QVariantList upcomingQml() const;

Q_SIGNALS:
    void changed();

private:
    struct Show
    {
        int tmdbId;
        QString imdbId, title, poster, backdrop;
    };
    QList<Show> followed() const;
    QCoro::Task<QList<CalendarEpisode>> episodesOf(Show show, qint64 now);

    JsonStore<CalendarData> m_store;
    AddonRepository *m_addons;
    Metadata *m_meta;
    ProgressRepository *m_progress;
    WatchlistRepository *m_watchlist;
    StremioSync *m_sync;
    Async::Mutex m_lock;
};
