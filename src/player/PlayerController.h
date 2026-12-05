#pragma once

#include "AddonRepository.h"
#include "CastManager.h"
#include "IntroLearner.h"
#include "MediaControls.h"
#include "MpvItem.h"
#include "PlaybackRequest.h"
#include "TorrentEngine.h"

#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <optional>

/**
 * Plays a PlaybackRequest with mpv: resolves the source (a link with headers, a torrent through the
 * engine, a downloaded file), picks audio and subtitles like the Android app, saves progress, learns
 * intros, finds the next episode. The Android app's PlayerActivity logic (Kotlin PlayerController).
 * Player.qml makes one, gives it the MpvItem, and starts requests.
 */
class PlayerController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(MpvItem *mpv READ mpv WRITE setMpv NOTIFY mpvChanged)
    /** {request, preparing, error, torrent, externalSubs, loadingSubs, hasNext, nextUp, ended,
     *  subtitleDelayMs, sleep, stoppedByTimer, intro, introUsed, introVisible, second, tracks, externalOn,
     *  canHandOff, noPeers, noPeersSeconds} */
    Q_PROPERTY(QVariantMap status READ status NOTIFY statusChanged)
    /** {positionMs, durationMs, paused, buffering, volume, muted, speed} — four times a second. */
    Q_PROPERTY(QVariantMap playback READ playback NOTIFY playbackChanged)
    Q_PROPERTY(bool autoplayNext READ autoplayNext NOTIFY statusChanged)
    /** {devices: [{udn, name}], searching, here, state: null | {name, connecting, playing, loading,
     *  positionMs, durationMs, failed}} */
    Q_PROPERTY(QVariantMap cast READ cast NOTIFY castChanged)
public:
    explicit PlayerController(QObject *parent = nullptr);
    ~PlayerController() override;

    MpvItem *mpv() const { return m_mpv; }
    void setMpv(MpvItem *mpv);
    QVariantMap status() const;
    QVariantMap playback() const;
    bool autoplayNext() const;
    QVariantMap cast() const;

    Q_INVOKABLE void start(const QVariantMap &request);
    void start(const PlaybackRequest &request);
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void seekBy(int seconds);
    Q_INVOKABLE void seekTo(double ms);
    Q_INVOKABLE void setVolume(int volume);
    Q_INVOKABLE void changeVolume(int delta);
    Q_INVOKABLE void toggleMute();
    Q_INVOKABLE void setSpeed(double speed);
    Q_INVOKABLE void retry();
    /** "Keep waiting": the torrent goes on looking for peers, without the "nobody is sharing this" card. */
    Q_INVOKABLE void keepWaiting();
    /** "Try another stream": asks the addons again and plays the best other source with people
     *  sharing it now (live tracker counts), from the same position. */
    Q_INVOKABLE void tryAnotherStream();
    Q_INVOKABLE void selectAudio(int trackId);
    Q_INVOKABLE void selectEmbeddedSubtitle(int trackId);
    Q_INVOKABLE void subtitlesOff();
    Q_INVOKABLE void selectExternalSubtitle(const QVariantMap &sub);
    /** Subtitle sync by hand: positive shows them later. Kept for this video. */
    Q_INVOKABLE void setSubtitleDelay(double ms);
    Q_INVOKABLE void loadExternalSubtitles();
    /** A subtitle file the user dropped on the player: shown now. */
    Q_INVOKABLE void addSubtitleFile(const QString &path);
    /** The second subtitle on (a map) or off (null); its language is remembered for this title. */
    Q_INVOKABLE void selectSecondSubtitle(const QVariant &sub);
    /** Night mode, clearer dialogue, volume boost: saved in Settings and applied now. */
    Q_INVOKABLE void setSound(const QString &name, const QVariant &value);
    Q_INVOKABLE void skipIntro();
    Q_INVOKABLE void playNext();
    /** Minutes (> 0), 0 for off, -1 for the end of the video. */
    Q_INVOKABLE void setSleepTimer(int minutes);
    /** "Keep watching on another device": pauses and sends the position to the Stremio account
     *  now, where Pierr on the other device (or Stremio) picks it up and offers it. */
    Q_INVOKABLE void handOff();
    /** Leaves the player: saves where it was and lets the torrent rest. */
    Q_INVOKABLE void close();
    /** "Watch on a TV": looks for TVs while the picker is open. */
    Q_INVOKABLE void openCastPicker() { m_cast.discover(); }
    Q_INVOKABLE void closeCastPicker() { m_cast.stopDiscovery(); }
    /** Sends what is playing to the TV [udn], from the same minute and with the internet subtitle. */
    Q_INVOKABLE void castTo(const QString &udn);
    /** Back to the computer, from where the TV was. */
    Q_INVOKABLE void stopCasting();
    Q_INVOKABLE QString trackLabel(const QVariantMap &track) const;
    Q_INVOKABLE QString languageLabel(const QString &lang) const { return Languages::label(lang); }

Q_SIGNALS:
    void mpvChanged();
    void statusChanged();
    void playbackChanged();
    void castChanged();
    /** Windows' media controls' Stop: the player should close. */
    void exitRequested();

private:
    struct Sleep
    {
        bool endOfVideo = false;
        qint64 endsAt = 0;
        int minutes = 0;
    };
    struct Status
    {
        std::optional<PlaybackRequest> request;
        QString preparing;
        QString error;
        std::optional<TorrentStats> torrent;
        std::optional<QList<StremioSubtitle>> externalSubs;
        bool loadingSubs = false;
        bool hasNext = false;
        std::optional<PlaybackRequest> nextUp;
        bool ended = false;
        qint64 subtitleDelayMs = 0;
        std::optional<Sleep> sleep;
        bool stoppedByTimer = false;
        std::optional<IntroSkip> intro;
        bool introUsed = false;
        std::optional<StremioSubtitle> second;
        QList<MpvTrack> tracks;
        std::optional<StremioSubtitle> externalOn;
        /** A torrent still loading with no peers for a while: offers another source. */
        bool noPeers = false;
    };
    struct Playback
    {
        qint64 positionMs = 0, durationMs = 0;
        bool paused = false, buffering = false;
        int volume = 100;
        bool muted = false;
        double speed = 1.0;
        /** What is loaded, as [start, end] fractions of the video: mpv's buffer and, for a
         *  torrent, its pieces on disk. */
        QVariantList loaded;
    };

    void begin(PlaybackRequest request);
    QCoro::Task<void> load(PlaybackRequest request, int generation);
    /** A partial download that failed to open: its source instead, when it can. */
    bool playRestOnline(PlaybackRequest request);
    QCoro::Task<QString> resolve(PlaybackRequest request);
    void poll();
    QVariantList loadedRanges() const;
    void onEnded();
    void saveProgress(bool ended = false, bool flush = true, bool handOff = false);
    /** A title the Stremio account can hold (an IMDb id), while signed in. */
    bool canHandOff() const;
    void applyLook();
    void applyLanguagePreferences(const PlaybackRequest &request);
    void applyPreferredSubtitles();
    bool restoreSubtitle(const QList<MpvTrack> &embedded);
    void autoExternalSubtitle(const QString &lang);
    void refreshTracks();
    void rememberChoice(const PlaybackRequest &request, const SubtitleChoice &choice, const QString &language);
    void applySubtitleDelay(qint64 ms);
    QCoro::Task<QList<StremioSubtitle>> fetchExternalSubtitles();
    void selectExternal(const StremioSubtitle &sub, bool automatic);
    void showSecond(const std::optional<StremioSubtitle> &sub);
    void autoSecondSubtitle(const QString &language);
    void saveIntro(const IntroSkip &intro);
    void maybePrefetchNext();
    QCoro::Task<std::optional<PlaybackRequest>> findNext(PlaybackRequest request);
    /** Every addon's sources for [id], as many as answered within [timeoutMs]. */
    static QCoro::Task<QList<StreamOption>> askAddons(QString type, QString id, int timeoutMs);
    void watchPeers();
    static QCoro::Task<std::optional<StreamOption>> findOtherStream(PlaybackRequest request, QSet<QString> tried);
    void fallAsleep();
    void changed() { Q_EMIT statusChanged(); }
    void showMediaControls(const PlaybackRequest &request);
    QCoro::Task<void> castNow(DlnaDevice device);
    QCoro::Task<std::optional<QList<SubtitleCue>>> subtitleForTv();
    /** What the TV is playing, while this player sent it there. */
    const CastState *tv() const { return m_castingHere && m_cast.state() ? &*m_cast.state() : nullptr; }
    static StremioSubtitle subFrom(const QVariantMap &map);
    static QVariantMap subMap(const StremioSubtitle &s);

    QPointer<MpvItem> m_mpv;
    std::optional<PlaybackRequest> m_pending;
    Status m_status;
    Playback m_playback;
    QTimer m_poll;
    QTimer m_sleepTimer;
    QTimer m_introTimer;
    int m_tick = 0;
    bool m_wasEnded = false;
    int m_generation = 0;
    int m_torrentId = -1;
    int m_torrentFile = 0;
    QList<QPair<double, double>> m_torrentHave;
    std::optional<QPair<QString, TorrentStream>> m_preparedTorrent;
    QString m_subtitleLanguage;
    std::optional<SubtitleChoice> m_savedSubtitle;
    bool m_userPickedText = false;
    bool m_autoSubtitlesDone = false;
    QString m_smartHandled;
    bool m_advancing = false;
    bool m_prefetching = false;
    bool m_fetchingSubs = false;
    IntroLearner m_introLearner;
    CastManager m_cast;
    MediaControls m_media;
    bool m_castingHere = false;
    QString m_currentUrl;
    /** A torrent from a hash plays: watchPeers() looks for it loading with no peers. */
    bool m_watchPeers = false;
    /** Since when it has been loading with no peers (ms since the epoch). */
    qint64 m_noPeersSince = 0;
    /** "Keep waiting" (or already switching): no more "nobody is sharing this" for this source. */
    bool m_noPeersHidden = false;
    /** Sources of this video that found nobody sharing them: "Try another stream" skips them. */
    QSet<QString> m_tried;
    QString m_triedFor;
    bool m_switching = false;
};
