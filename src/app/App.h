#pragma once

#include "ComicLibrary.h"
#include "DeviceLink.h"
#include "Downloads.h"
#include "EpisodeCalendar.h"
#include "Models.h"
#include "Progress.h"
#include "Reading.h"
#include "StremioSync.h"
#include "TorrentEngine.h"
#include "TrackerScrape.h"
#include "Settings.h"
#include "SuwayomiEngine.h"
#include "Tracking.h"
#include "WatchLog.h"
#include "Watchlist.h"

#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

#include <memory>

class Metadata;
class AddonRepository;
class StremioAccount;
class QQmlEngine;

class QJSEngine;

/**
 * The app's core, made once (the Kotlin DesktopGraph): stores, metadata, Stremio, torrents… C++
 * reaches it with App::instance(); QML as the `App` singleton.
 */
class App : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(SettingsRepository *settings READ settings CONSTANT)
    Q_PROPERTY(ProgressRepository *progress READ progress CONSTANT)
    Q_PROPERTY(WatchlistRepository *watchlist READ watchlist CONSTANT)
    Q_PROPERTY(Downloads *downloads READ downloads CONSTANT)
    Q_PROPERTY(EpisodeCalendar *episodes READ episodes CONSTANT)
    Q_PROPERTY(StremioSync *sync READ sync CONSTANT)
    /** "Download on…": the account's other devices. */
    Q_PROPERTY(DeviceLink *devices READ devices CONSTANT)
    Q_PROPERTY(ReadingRepository *reading READ reading CONSTANT)
    Q_PROPERTY(ComicLibrary *comics READ comics CONSTANT)
    Q_PROPERTY(SuwayomiEngine *suwayomi READ suwayomi CONSTANT)
    Q_PROPERTY(Tracking *tracking READ tracking CONSTANT)
    Q_PROPERTY(bool torrentsAvailable READ torrentsAvailable CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(bool hasTmdbKey READ hasTmdbKey NOTIFY settingsChanged)
    Q_PROPERTY(bool bench READ bench CONSTANT)
    /** Something left part-way on another device (a progress entry with its "label"), or null. */
    Q_PROPERTY(QVariant handoff READ handoff NOTIFY handoffChanged)
public:
    static App &instance();
    static App *create(QQmlEngine *, QJSEngine *);
    ~App() override;

    SettingsRepository *settings() const { return m_settings; }
    ProgressRepository *progress() const { return m_progress; }
    WatchlistRepository *watchlist() const { return m_watchlist; }
    WatchLogRepository *watchLog() const { return m_watchLog; }
    Metadata &meta() { return *m_meta; }
    AddonRepository &addons() { return *m_addons; }
    StremioAccount &stremio() { return *m_account; }
    StremioSync *sync() const { return m_sync; }
    WatchedMarks &marks() { return *m_marks; }
    TorrentEngine *torrents() const { return m_torrents; }
    /** Live seed counts from public trackers. */
    TrackerScrape &trackers() { return *m_trackers; }
    ReadingRepository *reading() const { return m_reading; }
    ComicLibrary *comics() const { return m_comics; }
    SuwayomiEngine *suwayomi() const { return m_suwayomi; }
    Tracking *tracking() const { return m_tracking; }
    bool torrentsAvailable() const;
    Downloads *downloads() const { return m_downloads; }
    DeviceLink *devices() const { return m_devices; }
    AutoDownloads &autoDownloads() { return *m_autoDownloads; }
    EpisodeCalendar *episodes() const { return m_episodes; }
    /** What runs once the window is up: default addons, the Stremio pull, unfinished downloads. */
    void startBackgroundWork();
    QString version() const;
    bool hasTmdbKey() const;
    bool bench() const { return m_bench; }
    void setBench(bool bench) { m_bench = bench; }

    /** What a list already knew about a title, so its page can paint before the full data arrives. */
    void putPreview(const MediaItem &item);
    std::optional<MediaItem> preview(Media::Type type, int id) const;
    Q_INVOKABLE void rememberPreview(const QVariantMap &item);

    /** Image URLs for TMDB paths at a size (full URLs pass through). */
    Q_INVOKABLE QString image(const QString &path, const QString &size) const { return Img::url(path, size); }
    /** Fetches a title's page ahead (the mouse rests on its poster). */
    Q_INVOKABLE void prefetch(const QVariantMap &item);
    Q_INVOKABLE void openUrl(const QString &url) const;
    /** Carrying on with a Continue entry: its download, or its last source if it can play; null
     *  means its page has to choose. */
    Q_INVOKABLE QVariant resumeRequest(const QVariantMap &entry) const;
    QVariant handoff() const;
    /** "Not now" on the handoff card. */
    Q_INVOKABLE void dismissHandoff(const QString &key);
    /** A progress entry by its key (a notification's click), or null. */
    Q_INVOKABLE QVariant progressEntry(const QString &key) const;
    /** Takes a title off Continue watching, here and in Stremio. */
    Q_INVOKABLE void removeFromContinue(const QVariantMap &entry);
    /** What was dropped on the window ([urls], or [text] such as a magnet link): {kind: "video",
     *  request} to play, {kind: "subtitle", path}, {kind: "comic", request} to read, or
     *  {kind: "none"}. */
    Q_INVOKABLE QVariantMap dropped(const QList<QUrl> &urls, const QString &text);
    /** Looks for new chapters of the followed series in a moment (one was just followed). */
    Q_INVOKABLE void checkChaptersSoon();
    /** The same when the last look is over an hour old (the Read screen opened). */
    Q_INVOKABLE void checkChaptersIfStale();
    /** Moves and sizes [window] in one step (QML sets x, y, width and height one at a time, and
     *  Windows adjusts each against the frame in between). */
    Q_INVOKABLE void placeWindow(QWindow *window, int x, int y, int width, int height) const;

    /** Writes every store (the app is closing). */
    void writeAll();

Q_SIGNALS:
    void settingsChanged();
    /** A short note for the window's toast, from work that outlives its screen. */
    void notice(const QString &text);
    /** A Windows notification (from the notification area): new episodes, a finished download.
     *  [action] is what clicking it opens: {screen: "Detail", type, id, season} or {screen:
     *  "Downloads"} or {tab}. */
    void notify(const QString &title, const QString &text, const QVariantMap &action);
    /** Another Pierr was started (it handed over and quit): [arguments] are its files or links. */
    void openRequested(const QStringList &arguments);
    void handoffChanged();

private:
    explicit App(QObject *parent = nullptr);

    SettingsRepository *m_settings;
    ProgressRepository *m_progress;
    WatchlistRepository *m_watchlist;
    WatchLogRepository *m_watchLog;
    std::unique_ptr<Metadata> m_meta;
    std::unique_ptr<AddonRepository> m_addons;
    std::unique_ptr<StremioAccount> m_account;
    StremioSync *m_sync;
    std::unique_ptr<WatchedMarks> m_marks;
    TorrentEngine *m_torrents;
    std::unique_ptr<TrackerScrape> m_trackers;
    Downloads *m_downloads;
    DeviceLink *m_devices;
    std::unique_ptr<AutoDownloads> m_autoDownloads;
    EpisodeCalendar *m_episodes;
    ReadingRepository *m_reading;
    ComicLibrary *m_comics;
    SuwayomiEngine *m_suwayomi;
    Tracking *m_tracking;
    QHash<QString, MediaItem> m_previews;
    bool m_bench = false;
    QTimer *m_episodeCheck = nullptr;
    QTimer *m_chapterCheck = nullptr;
    QTimer *m_handoffCheck = nullptr;
    bool m_checkingChapters = false;
    bool m_checkingHandoff = false;

    QCoro::Task<void> checkEpisodes();
    QCoro::Task<void> checkChapters();
    QCoro::Task<void> checkHandoff();
    void announceFinished(const QString &downloadId);
    void announceReceived(const QList<DownloadItem> &items, const QString &from);
    void applyStartWithWindows();
};

/** A QML item (a JS object from a list) as a MediaItem. */
MediaItem mediaItemFrom(const QVariantMap &map);
