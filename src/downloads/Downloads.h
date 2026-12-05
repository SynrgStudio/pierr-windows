#pragma once

#include "JsonStore.h"
#include "PlaybackRequest.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QtQml/qqmlregistration.h>

#include <QCoro/QCoroTask>

class SettingsRepository;
class ProgressRepository;
class AddonRepository;
class TorrentEngine;
class Metadata;

namespace Download {
Q_NAMESPACE
enum class Status { Queued, Downloading, WaitingWifi, Paused, Done, Failed };
Q_ENUM_NS(Status)
}

/** A subtitle saved with a download: [url] is the local file, [source] the address it came from. */
struct SavedSubtitle
{
    Q_GADGET
    Q_PROPERTY(QString url MEMBER url)
    Q_PROPERTY(QString source MEMBER source)
    Q_PROPERTY(QString lang MEMBER lang)
public:
    bool operator==(const SavedSubtitle &) const = default;
    QString url;
    QString source;
    QString lang;
};

/** One downloaded (or downloading) movie or episode; [id] is its progress key, so one per video. */
struct DownloadItem
{
    Q_GADGET
    Q_PROPERTY(QString id MEMBER id)
    Q_PROPERTY(Media::Type type MEMBER type)
    Q_PROPERTY(int tmdbId MEMBER tmdbId)
    Q_PROPERTY(QString imdbId MEMBER imdbId)
    Q_PROPERTY(QVariant season MEMBER season)
    Q_PROPERTY(QVariant episode MEMBER episode)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(QString episodeTitle MEMBER episodeTitle)
    Q_PROPERTY(QString poster MEMBER poster)
    Q_PROPERTY(QString backdrop MEMBER backdrop)
    Q_PROPERTY(QString still MEMBER still)
    Q_PROPERTY(SavedStream stream MEMBER stream)
    Q_PROPERTY(Download::Status status MEMBER status)
    Q_PROPERTY(qint64 bytes MEMBER bytes)
    Q_PROPERTY(qint64 total MEMBER total)
    Q_PROPERTY(QString file MEMBER file)
    Q_PROPERTY(QString error MEMBER error)
    Q_PROPERTY(qint64 addedAt MEMBER addedAt)
    Q_PROPERTY(QList<SavedSubtitle> subtitles MEMBER subtitles)
    Q_PROPERTY(double fromFraction MEMBER fromFraction)
    Q_PROPERTY(qint64 fromMs MEMBER fromMs)
    Q_PROPERTY(bool partial READ partial STORED false)
    Q_PROPERTY(double fraction READ fraction STORED false)
    Q_PROPERTY(bool active READ active STORED false)
public:
    bool operator==(const DownloadItem &) const = default;
    QString id;
    Media::Type type = Media::Type::Movie;
    int tmdbId = 0;
    QString imdbId;
    QVariant season;
    QVariant episode;
    QString title;
    QString episodeTitle;
    QString poster;
    QString backdrop;
    QString still;
    SavedStream stream;
    Download::Status status = Download::Status::Queued;
    qint64 bytes = 0;
    qint64 total = 0;
    /** Where the finished file is. */
    QString file;
    QString error;
    qint64 addedAt = 0;
    QList<SavedSubtitle> subtitles;
    /** Only the rest of the video: where the saved part starts, as a fraction of the file (0: all
     *  of it). The beginning of the file (headers, fonts) is saved too; the part in between is a
     *  hole (a sparse file). Same as the Android app. */
    double fromFraction = 0;
    /** With fromFraction: the earliest position safe to play (seeks stop there). */
    qint64 fromMs = 0;

    bool partial() const { return fromFraction > 0; }
    /** What the finished file takes: only the saved part of one with a hole. */
    qint64 savedBytes() const;
    double fraction() const { return total > 0 ? std::clamp(double(bytes) / total, 0.0, 1.0) : 0.0; }
    bool active() const { return status == Download::Status::Queued || status == Download::Status::Downloading || status == Download::Status::WaitingWifi; }
    /** The finished file, if it is still there. */
    QString localFile() const;
    /** Plays the file, from where the progress says it was left. */
    PlaybackRequest playback(qint64 resumeMs = 0) const;
};

struct DownloadData
{
    Q_GADGET
    Q_PROPERTY(QList<DownloadItem> items MEMBER items)
public:
    bool operator==(const DownloadData &) const = default;
    QList<DownloadItem> items;
};

/**
 * Saves movies and episodes to watch without internet (downloads.json). Torrents download with
 * rqbit into its cache and, once complete, the file moves to the download folder; direct links
 * download over HTTP, resuming where they stopped. One at a time, in the app.
 */
class Downloads : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    /** Newest first. */
    Q_PROPERTY(QVariantList items READ itemsQml NOTIFY changed)
    /** id -> {bps, peers} */
    Q_PROPERTY(QVariantMap speed READ speedQml NOTIFY speedChanged)
    Q_PROPERTY(QString folder READ dir NOTIFY changed)
    Q_PROPERTY(double usedBytes READ usedBytes NOTIFY changed)
public:
    Downloads(SettingsRepository *settings, ProgressRepository *progress, AddonRepository *addons, TorrentEngine *torrents, QObject *parent = nullptr);

    const QList<DownloadItem> &list() const { return m_store.value().items; }
    std::optional<DownloadItem> get(const QString &id) const;
    /** The finished download of a video, if its file is still there. */
    std::optional<DownloadItem> local(const QString &key) const;
    QString dir() const;

    void add(DownloadItem item);
    Q_INVOKABLE void pause(const QString &id);
    Q_INVOKABLE void resume(const QString &id);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void openFolder() const;
    /** Free space where downloads go. */
    Q_INVOKABLE double freeBytes() const;
    /** "1.2 GB", "350 MB", "40 KB". */
    Q_INVOKABLE static QString formatBytes(double bytes);
    /** The status line of a download: "45% · 2.1 MB/s · 12 peers · 1.1 GB of 2.3 GB"… */
    Q_INVOKABLE QString statusLine(const QVariantMap &item) const;
    /** Plays a finished download, from where it was left. */
    Q_INVOKABLE QVariantMap playback(const QVariantMap &item) const;
    /** After a restart: carry on with what was left halfway. */
    void resumePending();
    /** The original address of a subtitle saved with a download (or [url] itself). */
    QString subtitleSource(const QString &url) const;
    double usedBytes() const;

    QVariantList itemsQml() const;
    QVariantMap speedQml() const { return m_speed; }

Q_SIGNALS:
    void changed();
    void speedChanged();
    void finished(const QString &id);

private:
    void setStatus(const QString &id, Download::Status status, const QString &error = {});
    void update(const QString &id, const std::function<void(DownloadItem &)> &change);
    void deleteFiles(const DownloadItem &item);
    QString partFile(const DownloadItem &item) const;
    static QString safeName(const DownloadItem &item);
    bool stillWanted(const QString &id);
    void startQueue();
    QCoro::Task<void> runQueue();
    QCoro::Task<void> saveSubtitles(DownloadItem item);
    QCoro::Task<void> downloadTorrent(DownloadItem item);
    QCoro::Task<void> downloadHttp(DownloadItem item);
    QCoro::Task<void> downloadTorrentPart(DownloadItem item);
    QCoro::Task<void> downloadHttpPart(DownloadItem item);
    void setSpeed(const QString &id, qint64 bps, int peers = -1);

    JsonStore<DownloadData> m_store;
    SettingsRepository *m_settings;
    ProgressRepository *m_progress;
    AddonRepository *m_addons;
    TorrentEngine *m_torrents;
    QVariantMap m_speed;
    bool m_running = false;
};

/**
 * Downloads chosen by the app rather than by the user on a stream: a whole season, and smart
 * downloads (an episode watched from a download is deleted and the next one downloads). Streams
 * are picked with StreamRules, keeping the release of the episode before when it can.
 */
class AutoDownloads
{
public:
    AutoDownloads(Downloads *downloads, AddonRepository *addons, Metadata *meta, SettingsRepository *settings, TorrentEngine *torrents)
        : m_downloads(downloads), m_addons(addons), m_meta(meta), m_settings(settings), m_torrents(torrents) {}

    struct SeasonResult
    {
        int queued = 0;
        int missing = 0;
    };

    /** What every enabled addon answers for one video, then the rules' pick. */
    QCoro::Task<std::optional<SavedStream>> bestStream(Media::Type type, QString stremioId, std::optional<SavedStream> previous);
    /** "Download the rest": [entry] from a little before where it was left to the end (all of it
     *  when little was watched), with the source it was played with, or the rules' pick. False
     *  when there is no source. A download of it already there or under way stays as it is. */
    QCoro::Task<bool> downloadRest(ProgressEntry entry);
    /** Queues the released episodes of a season that aren't downloaded yet, in order. */
    QCoro::Task<SeasonResult> downloadSeason(Details details, QList<Episode> episodes, std::optional<SavedStream> previous);
    /** Smart downloads: [request] (an episode played from a download) was watched to the end. */
    void episodeFinished(const PlaybackRequest &request);

private:
    QCoro::Task<std::optional<Episode>> nextEpisode(int tmdbId, int season, int episode);

    Downloads *m_downloads;
    AddonRepository *m_addons;
    Metadata *m_meta;
    SettingsRepository *m_settings;
    TorrentEngine *m_torrents;
};
