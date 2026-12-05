#pragma once

#include "Async.h"
#include "Models.h"
#include "Progress.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <QCoro/QCoroTask>

#include <optional>

class StremioAccount;
class AddonRepository;
class SettingsRepository;
class ProgressRepository;
class WatchlistRepository;
class Metadata;
class DeviceLink;

/**
 * Keeps "Continue watching" and "My list" in step with the Stremio account's library, the same one
 * Stremio uses. Stremio keys titles by IMDb id and keeps one playback state per title (the video in
 * progress and its offset); a library item that is not "removed" is in the list, and a "temp" one
 * exists only because it was watched.
 */
class StremioSync : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool syncing READ syncing NOTIFY syncingChanged)
public:
    struct Result
    {
        int continueWatching = 0;
        int added = 0;
    };
    /** What the account says was watched: a movie, or a series' video ids ("tt…:season:episode"). */
    struct RemoteWatched
    {
        bool movie = false;
        QSet<QString> videos;
    };

    StremioSync(StremioAccount *account, AddonRepository *addons, SettingsRepository *settings, ProgressRepository *progress,
        WatchlistRepository *watchlist, Metadata *meta, QObject *parent = nullptr);

    bool syncing() const { return m_syncing; }
    /** "Download on…": each pull also hands it the library (the devices, downloads sent here). */
    void setDevices(DeviceLink *devices) { m_devices = devices; }

    /** On app start or return: at most once a minute, errors stay quiet (offline is normal). */
    void pullInBackground();
    QCoro::Task<Result> pull();
    /** For the background check: pulls only when the library changed since the last look, which
     *  datastoreMeta tells without sending the items. True if it pulled. Throws when the pull fails. */
    QCoro::Task<bool> pullIfChanged();
    /** After the player saves (pause, exit, end): send it, collapsing bursts into one write.
     *  [immediate] skips the wait: "keep watching on another device" wants it there now. */
    void progressChanged(const ProgressEntry &entry, bool immediate = false);
    /** Removed from "Continue watching": back to 0 in the account too, which is what Stremio does. */
    void dismissed(const ProgressEntry &entry);
    void watchlistChanged(const MediaItem &item, const QString &imdbId, bool added);
    QCoro::Task<std::optional<RemoteWatched>> remoteWatched(Media::Type type, QString imdb);
    /** Marks a movie, or some videos of a series ("tt…:1:2"), watched or not in the account, the
     *  way Stremio does; with [advance], "continue watching" moves past a now watched episode. */
    void setWatched(Media::Type type, const QString &imdb, const QString &title, const QString &poster, const QStringList &videoIds, bool watched, bool advance = true);
    /** Stremio's per-title "notify me about new videos" (the bell). */
    void setNotify(const QString &imdb, bool notify);

Q_SIGNALS:
    void syncingChanged();

private:
    struct Remote;
    bool signedIn() const;
    QCoro::Task<Result> doPull();
    QCoro::Task<bool> mergeProgress(Remote r, MediaItem item, std::optional<SavedStream> stream);
    QCoro::Task<void> pushProgress(ProgressEntry entry, QString imdb);
    QCoro::Task<void> applyWatched(Media::Type type, QString imdb, QString title, QString poster, QStringList videoIds, bool watched, bool advance);
    QCoro::Task<QString> imdbFor(MediaItem item);
    static QJsonObject libraryEntry(const std::optional<QJsonObject> &existing, const QString &imdb, Media::Type type, const QString &title, const QString &poster, bool inLibrary);
    static QJsonObject newItem(const QString &imdb, Media::Type type, const QString &title, const QString &poster);

    StremioAccount *m_account;
    AddonRepository *m_addons;
    SettingsRepository *m_settings;
    ProgressRepository *m_progress;
    WatchlistRepository *m_watchlist;
    Metadata *m_meta;
    DeviceLink *m_devices = nullptr;
    Async::Mutex m_pullLock;
    /** Watched marks read, change and write a whole library item: one at a time. */
    Async::Mutex m_marksLock;
    QHash<QString, QTimer *> m_pendingProgress;
    bool m_syncing = false;
    qint64 m_lastPull = 0;
};

/** A title as marking it watched needs it. */
struct MarkTitle
{
    Media::Type type;
    int tmdbId;
    QString imdbId, title, poster, backdrop;
    QVariant runtimeMin;
};

/** The movie itself (no season/episode) or one episode. */
struct MarkVideo
{
    QVariant season, episode;
    QString name, still;
    QVariant runtimeMin;
};

/** "Watched" by hand: here a progress entry at the end (or none), in the Stremio account the same
 *  mark Stremio shows. */
class WatchedMarks
{
public:
    WatchedMarks(ProgressRepository *progress, StremioSync *sync) : m_progress(progress), m_sync(sync) {}
    void set(const MarkTitle &title, const QList<MarkVideo> &videos, bool watched);

private:
    ProgressRepository *m_progress;
    StremioSync *m_sync;
};
