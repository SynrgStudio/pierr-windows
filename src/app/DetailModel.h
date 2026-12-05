#pragma once

#include "AddonRepository.h"
#include "Downloads.h"
#include "Models.h"
#include "PlaybackRequest.h"
#include "StremioSync.h"
#include "TrackerScrape.h"

#include <QObject>
#include <QQmlParserStatus>
#include <QSet>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <optional>

/** What a sources list is for: the movie, or one episode. */
struct StreamTarget
{
    QVariant season, episode;
    QString episodeTitle, still;
    bool operator==(const StreamTarget &o) const { return season == o.season && episode == o.episode; }
    QVariantMap toMap() const;
    static StreamTarget fromMap(const QVariantMap &map);
};

/**
 * A title's page: details, seasons, progress, marks, the sources list and what the big button
 * plays (the Android app's DetailViewModel). QML sets mediaType, tmdbId (and autoplay, season);
 * it loads once they are set.
 */
class DetailModel : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QString mediaType MEMBER m_typeName)
    Q_PROPERTY(int tmdbId MEMBER m_id)
    Q_PROPERTY(bool autoplay MEMBER m_autoplay)
    Q_PROPERTY(int initialSeason MEMBER m_initialSeason)

    Q_PROPERTY(QVariant details READ detailsQml NOTIFY stateChanged)
    /** Details only hold what the list knew (title, images, overview); TMDB has not answered yet. */
    Q_PROPERTY(bool partial READ partial NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(int season READ season NOTIFY stateChanged)
    /** Null while loading. */
    Q_PROPERTY(QVariant episodes READ episodesQml NOTIFY stateChanged)
    Q_PROPERTY(QVariant saga READ sagaQml NOTIFY stateChanged)

    /** progress key -> entry, for this title. */
    Q_PROPERTY(QVariantMap progress READ progressQml NOTIFY progressChanged)
    /** Progress keys that count as watched (here, or in the Stremio account). */
    Q_PROPERTY(QStringList watched READ watchedQml NOTIFY progressChanged)
    Q_PROPERTY(QString mainLabel READ mainLabel NOTIFY progressChanged)
    /** The big button resumes directly, so the page also offers "Streams". */
    Q_PROPERTY(bool resumesDirectly READ resumesDirectly NOTIFY progressChanged)
    Q_PROPERTY(bool inWatchlist READ inWatchlist NOTIFY listChanged)
    /** For a followed series: whether new episodes show up in Continue; null otherwise. */
    Q_PROPERTY(QVariant alerts READ alerts NOTIFY listChanged)
    /** progress key -> download item, for this title. */
    Q_PROPERTY(QVariantMap downloads READ downloadsQml NOTIFY downloadsChanged)
    Q_PROPERTY(bool seasonBusy READ seasonBusy NOTIFY seasonBusyChanged)
    Q_PROPERTY(bool torrentsReady READ torrentsReady CONSTANT)
    /** The sources list, or null: {target, groups: [{addon, state, streams, message}], resume, error, auto,
     *  swarms: {infoHash: {seeders, leechers}} (live counts from the trackers, as they come in)}. */
    Q_PROPERTY(QVariant streams READ streamsQml NOTIFY streamsChanged)

public:
    explicit DetailModel(QObject *parent = nullptr);
    ~DetailModel() override;

    void classBegin() override {}
    void componentComplete() override;

    Q_INVOKABLE void load();
    Q_INVOKABLE void selectSeason(int number);
    Q_INVOKABLE void setEpisodesWatched(const QVariantList &episodes, bool watched);
    Q_INVOKABLE void setMovieWatched(bool watched);
    Q_INVOKABLE void toggleAlerts();
    Q_INVOKABLE void toggleWatchlist();
    Q_INVOKABLE void download(const QVariantMap &target, const QVariantMap &saved);
    /** "Download on…" another device of the account ([device] from App.devices.others): it starts
     *  there on its next look at the account. */
    Q_INVOKABLE void sendDownload(const QVariantMap &device, const QVariantMap &target, const QVariantMap &saved);
    Q_INVOKABLE void playDownloaded(const QVariantMap &item);
    /** The big button: the movie, or the episode you are on / the next one. */
    Q_INVOKABLE void playMain();
    /** "Streams": the sources list for what the big button would play. */
    Q_INVOKABLE void chooseSource();
    Q_INVOKABLE void openEpisode(const QVariantMap &episode);
    Q_INVOKABLE void downloadSeason();
    Q_INVOKABLE void openStreams(const QVariantMap &target, bool automatic = false);
    Q_INVOKABLE void cancelAuto();
    Q_INVOKABLE void closeStreams();
    Q_INVOKABLE void warmUp(const QVariantMap &saved);
    /** A source picked in the list: plays it. */
    Q_INVOKABLE void pick(const QVariantMap &target, const QVariantMap &saved);
    /** "Downloaded", "Downloading 45%"… */
    Q_INVOKABLE QString downloadLabel(const QVariantMap &item) const;

    QVariant detailsQml() const;
    bool partial() const { return m_partial; }
    QString error() const { return m_error; }
    int season() const { return m_season; }
    QVariant episodesQml() const;
    QVariant sagaQml() const;
    QVariantMap progressQml() const;
    QStringList watchedQml() const;
    QString mainLabel() const;
    bool resumesDirectly() const;
    bool inWatchlist() const;
    QVariant alerts() const;
    QVariantMap downloadsQml() const;
    bool seasonBusy() const { return m_seasonBusy; }
    bool torrentsReady() const;
    QVariant streamsQml() const;

Q_SIGNALS:
    void stateChanged();
    void progressChanged();
    void listChanged();
    void downloadsChanged();
    void seasonBusyChanged();
    void streamsChanged();
    /** Playback to start (the window plays it). */
    void playRequest(const QVariantMap &request);
    /** A short note for a toast. */
    void message(const QString &text);

private:
    /** What downloading [saved] for [target] (one of the streams list's) saves. */
    std::optional<DownloadItem> downloadItem(const QVariantMap &target, const QVariantMap &saved) const;

    struct StreamsUi
    {
        StreamTarget target;
        QList<AddonStreams> groups;
        std::optional<ProgressEntry> resume;
        QString error;
        bool automatic = false;
        /** Live seed counts from the trackers, by info hash, as they come in. */
        QHash<QString, Swarm> swarms;
        /** Torrents of this list whose live counts were asked for, and the requests still out. */
        QSet<QString> scraped;
        int scrapesInFlight = 0;
    };

    QMap<QString, ProgressEntry> progressMap() const;
    std::optional<ProgressEntry> latest() const;
    QCoro::Task<std::optional<StreamTarget>> mainTarget();
    QCoro::Task<StreamTarget> episodeTarget(int season, int episode);
    std::optional<PlaybackRequest> playbackRequest(const StreamTarget &target, const SavedStream &stream) const;
    void play(const PlaybackRequest &request);
    void openStreamsFor(const StreamTarget &target, bool automatic);
    void autoPick(const StreamTarget &target, qint64 opened, bool force);
    /** Asks the trackers how many seed the torrents [update] brought, right now. */
    void scrapeLiveSeeds(const AddonStreams &update, const StreamTarget &target, qint64 opened, std::shared_ptr<bool> cancelled);
    std::optional<SavedStream> lastStreamOfTitle() const;
    MarkTitle markTitle() const;
    void loadRemoteWatched(Details details);
    bool playable(const SavedStream &saved) const;

    Media::Type m_type = Media::Type::Movie;
    QString m_typeName;
    int m_id = 0;
    bool m_autoplay = false;
    int m_initialSeason = -1;

    std::optional<Details> m_details;
    bool m_partial = false;
    QString m_error;
    int m_season = -1;
    std::optional<QList<Episode>> m_episodes;
    std::optional<Saga> m_saga;
    std::optional<StremioSync::RemoteWatched> m_remote;
    bool m_seasonBusy = false;
    std::optional<StreamsUi> m_streams;
    std::shared_ptr<bool> m_streamsCancelled;
    int m_seasonRequest = 0;
    /** Lets coroutines that outlive the page see that it is gone. */
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};
