#include "PlayerController.h"

#include "App.h"
#include "Async.h"
#include "Downloads.h"
#include "Http.h"
#include "Json.h"
#include "Metadata.h"
#include "StreamFallback.h"
#include "Strings.h"
#include "StremioSync.h"
#include "WatchLog.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QQuickWindow>
#include <QUrl>

namespace {
/** The next episode is looked up (and its torrent started) this long before the end. */
constexpr qint64 kPrefetchBeforeEndMs = 180'000;
/** A torrent that loads this long without a single peer gets "Try another stream". */
constexpr qint64 kNoPeersMs = 20'000;
/** How long "Try another stream" waits for the addons. */
constexpr int kOtherStreamMs = 20'000;

QString seconds(qint64 ms) { return QString::number(ms / 1000.0, 'f', 3); }

/** A downloaded file's path for mpv (it reads paths better than file:// URLs). */
QString playablePath(const QString &url) { return url.startsWith(QLatin1String("file:")) ? QUrl(url).toLocalFile() : url; }
}

// --- The controller ---------------------------------------------------------------------------

PlayerController::PlayerController(QObject *parent)
    : QObject(parent), m_introLearner([this](IntroSkip intro) { saveIntro(intro); })
{
    m_poll.setInterval(250);
    connect(&m_poll, &QTimer::timeout, this, &PlayerController::poll);
    m_sleepTimer.setSingleShot(true);
    connect(&m_sleepTimer, &QTimer::timeout, this, &PlayerController::fallAsleep);
    m_introTimer.setSingleShot(true);
    m_introTimer.setInterval(IntroLearner::MergeMs + 500);
    connect(&m_introTimer, &QTimer::timeout, this, [this] { m_introLearner.finish(); });
    connect(App::instance().settings(), &SettingsRepository::changed, this, [this] { applyLook(); changed(); });
    connect(&m_cast, &CastManager::changed, this, &PlayerController::castChanged);
    const auto playing = [this] { return tv() ? tv()->playing : !m_playback.paused; };
    connect(&m_media, &MediaControls::playRequested, this, [this, playing] { if (!playing()) togglePause(); });
    connect(&m_media, &MediaControls::pauseRequested, this, [this, playing] { if (playing()) togglePause(); });
    connect(&m_media, &MediaControls::nextRequested, this, [this] { if (m_status.hasNext) playNext(); });
    connect(&m_media, &MediaControls::stopRequested, this, &PlayerController::exitRequested);
    connect(&m_media, &MediaControls::seekRequested, this, [this](qint64 ms) { seekTo(double(ms)); });
}

void PlayerController::showMediaControls(const PlaybackRequest &request)
{
    // The bench's and tour's players stay out of Windows' media flyout.
    if (!m_mpv || m_mpv->property("silent").toBool()) return;
    MediaControls::Info info;
    info.title = request.title;
    info.subtitle = request.type == Media::Type::Tv ? request.displaySubtitle() : QString();
    info.image = request.poster.isEmpty() ? request.still : request.poster;
    info.hasNext = request.type == Media::Type::Tv;
    m_media.show(m_mpv->window(), info);
}

PlayerController::~PlayerController() { close(); }

bool PlayerController::autoplayNext() const { return App::instance().settings()->current().autoplayNext; }

void PlayerController::setMpv(MpvItem *mpv)
{
    if (m_mpv == mpv) return;
    m_mpv = mpv;
    Q_EMIT mpvChanged();
    if (!mpv) return;
    applyLook();
    m_poll.start();
    if (m_pending) {
        const PlaybackRequest r = *m_pending;
        m_pending.reset();
        begin(r);
    }
}

void PlayerController::start(const QVariantMap &map) { start(Json::fromObject<PlaybackRequest>(QJsonObject::fromVariantMap(map))); }

void PlayerController::start(const PlaybackRequest &request) { begin(request); }

static QString preparingText(const PlaybackRequest &r)
{
    return !r.stream.infoHash.isEmpty() && r.stream.url.isEmpty() ? Strings::get("player_connecting_torrent") : Strings::get("player_loading");
}

void PlayerController::begin(PlaybackRequest request)
{
    // Another video (the next episode): it plays here, the TV lets go of the last one.
    if (m_castingHere) {
        saveProgress();
        m_castingHere = false;
        m_cast.stop();
    }
    m_currentUrl.clear();
    m_watchPeers = request.stream.url.isEmpty() && !request.stream.infoHash.isEmpty();
    m_noPeersSince = QDateTime::currentMSecsSinceEpoch();
    m_noPeersHidden = false;
    // Another video: the sources tried for the last one don't count against this one.
    if (m_triedFor != request.progressKey()) {
        m_tried.clear();
        m_triedFor = request.progressKey();
    }
    if (!m_mpv) {
        m_pending = request;
        m_status = Status{};
        m_status.request = request;
        m_status.preparing = preparingText(request);
        changed();
        return;
    }
    m_introTimer.stop();
    m_introLearner.finish();
    const int previousTorrent = m_torrentId;
    m_torrentId = -1;
    m_torrentHave.clear();
    m_playback.loaded.clear();
    m_autoSubtitlesDone = false;
    m_userPickedText = false;
    m_fetchingSubs = false;
    m_prefetching = false;
    const auto sleep = m_status.sleep;
    m_status = Status{};
    m_status.request = request;
    m_status.preparing = preparingText(request);
    m_status.hasNext = request.type == Media::Type::Tv;
    m_status.sleep = sleep;
    changed();
    showMediaControls(request);
    applyLanguagePreferences(request);
    const int generation = ++m_generation;
    if (previousTorrent >= 0 && !(m_preparedTorrent && m_preparedTorrent->second.torrentId == previousTorrent))
        Async::launch([previousTorrent]() { return App::instance().torrents()->close(previousTorrent); });
    QPointer<PlayerController> self(this);
    Async::launch([self, request, generation]() -> QCoro::Task<void> {
        if (self) co_await self->load(request, generation);
    });
}

QCoro::Task<void> PlayerController::load(PlaybackRequest request, int generation)
{
    QPointer<PlayerController> self(this);
    QString url;
    try {
        url = co_await resolve(request);
    } catch (const HttpError &e) {
        if (!self || generation != m_generation) co_return;
        m_status.error = e.text.isEmpty() ? Strings::get("player_error_cant_open") : e.text;
        m_status.preparing.clear();
        changed();
        co_return;
    }
    if (!self || generation != m_generation || !m_mpv) co_return;
    m_currentUrl = url;
    m_mpv->load(playablePath(url), request.startPositionMs / 1000.0, request.stream.headers);
    m_mpv->set("pause", "no");
    // Wait for the file, then its tracks.
    const qint64 until = QDateTime::currentMSecsSinceEpoch() + 120'000;
    while (self && m_mpv && generation == m_generation && QDateTime::currentMSecsSinceEpoch() < until) {
        const auto state = m_mpv->fileState();
        if (state == MpvItem::FileState::Loaded || state == MpvItem::FileState::Failed || state == MpvItem::FileState::Ended) break;
        co_await Async::sleep(50);
    }
    if (!self || generation != m_generation || !m_mpv) co_return;
    const auto state = m_mpv->fileState();
    if (state == MpvItem::FileState::Failed && playRestOnline(request)) co_return;
    if (state == MpvItem::FileState::Failed) {
        m_status.error = Strings::get("player_error_cant_open") + " (" + m_mpv->error() + ")";
        m_status.preparing.clear();
    } else if (state != MpvItem::FileState::Loaded && state != MpvItem::FileState::Ended) {
        m_status.error = Strings::get("player_error_cant_open");
        m_status.preparing.clear();
    } else {
        m_status.preparing.clear();
        m_status.tracks = m_mpv->tracks();
        applyPreferredSubtitles();
    }
    changed();
}

QCoro::Task<QString> PlayerController::resolve(PlaybackRequest request)
{
    const SavedStream &stream = request.stream;
    if (!stream.url.isEmpty()) co_return stream.url;
    if (stream.infoHash.isEmpty()) throw HttpError(0, Strings::get("player_error_no_link"));
    TorrentEngine *torrents = App::instance().torrents();
    TorrentStream torrent;
    if (m_preparedTorrent && m_preparedTorrent->first == stream.infoHash.toLower()) {
        torrent = m_preparedTorrent->second;
    } else {
        torrent = co_await torrents->open(stream);
    }
    m_preparedTorrent.reset();
    m_torrentId = torrent.torrentId;
    m_torrentFile = torrent.fileIdx;
    co_return torrent.url;
}

// --- Position, progress, the end -------------------------------------------------------------

void PlayerController::poll()
{
    if (!m_mpv) return;
    MpvItem *m = m_mpv;
    const auto state = m->fileState();
    m_playback.positionMs = qint64(m->number("time-pos") * 1000);
    m_playback.durationMs = qint64(m->number("duration") * 1000);
    m_playback.paused = m->flag("pause");
    // "seeking": after a jump (or starting from where it was left) mpv waits for data there without
    // being paused for cache; on a torrent that part may still have to come from peers.
    m_playback.buffering = m->flag("paused-for-cache") || m->flag("seeking") || (state == MpvItem::FileState::Loading && m_status.request);
    m_playback.volume = int(m->number("volume", 100));
    m_playback.muted = m->flag("mute");
    m_playback.speed = m->number("speed", 1.0);
    if (m_tick % 4 == 0) m_playback.loaded = loadedRanges();
    Q_EMIT playbackChanged();

    const bool ended = state == MpvItem::FileState::Ended || m->flag("eof-reached");
    if (const CastState *t = tv()) {
        m_media.setPlaying(t->playing);
        m_media.setTimeline(t->positionMs, t->durationMs);
    } else {
        m_media.setPlaying(!m_playback.paused && !ended && state != MpvItem::FileState::Loading);
        m_media.setTimeline(m_playback.positionMs, m_playback.durationMs);
    }
    if (ended && !m_wasEnded) onEnded();
    m_wasEnded = ended;
    if (m_status.ended != ended) {
        m_status.ended = ended;
        changed();
    }
    // Once a second while a torrent plays: its peers and speed (shown while it loads). Not while
    // another source is being looked for: that one is being left.
    if (m_tick % 4 == 0 && m_torrentId >= 0 && !m_switching) {
        QPointer<PlayerController> self(this);
        const int id = m_torrentId, file = m_torrentFile;
        Async::launch([self, id, file]() -> QCoro::Task<void> {
            const auto stats = co_await App::instance().torrents()->stats(id);
            if (!self || self->m_torrentId != id) co_return;
            self->m_status.torrent = stats;
            if (!self->m_status.preparing.isEmpty() || self->m_playback.buffering) self->changed();
            const auto have = co_await App::instance().torrents()->haveRanges(id, file);
            if (self && self->m_torrentId == id) self->m_torrentHave = have;
        });
    }
    if (m_tick % 4 == 0) watchPeers();
    if (++m_tick % 20 == 0) {
        // Every 5 s.
        const auto &r = m_status.request;
        const bool playingHere = !m_playback.paused && !ended && m_playback.durationMs > 0;
        const bool playingOnTv = tv() && tv()->playing;
        if (r && (playingHere || playingOnTv)) {
            saveProgress(false, false);
            if (r->tmdbId != 0) App::instance().watchLog()->add(r->type, r->tmdbId, r->title, r->poster, 5);
        }
        maybePrefetchNext();
        // The sleep timer's minutes left, and when to show "Skip intro".
        changed();
    }
}

void PlayerController::onEnded()
{
    saveProgress(true);
    if (m_status.sleep && m_status.sleep->endOfVideo) {
        m_status.sleep.reset();
        m_status.stoppedByTimer = true;
        changed();
    }
}

bool PlayerController::canHandOff() const
{
    return m_status.request && !m_status.request->imdbId.isEmpty() && !App::instance().settings()->current().stremioAuthKey.isEmpty();
}

void PlayerController::handOff()
{
    if (!canHandOff()) return;
    if (m_castingHere) {
        if (tv() && tv()->playing) m_cast.togglePause();
    } else if (m_mpv) {
        m_mpv->set("pause", "yes");
    }
    saveProgress(false, true, true);
    Q_EMIT App::instance().notice(Strings::get("player_handoff_sent"));
}

void PlayerController::saveProgress(bool ended, bool flush, bool handOff)
{
    if (!m_status.request) return;
    const PlaybackRequest &r = *m_status.request;
    // A file or torrent opened on its own: no title to keep its place under.
    if (r.tmdbId == 0 && r.imdbId.isEmpty()) return;
    const CastState *onTv = tv() && tv()->durationMs > 0 ? tv() : nullptr;
    const qint64 duration = onTv ? onTv->durationMs : m_playback.durationMs;
    if (duration <= 0) return;
    ProgressEntry e;
    e.key = r.progressKey();
    e.type = r.type;
    e.tmdbId = r.tmdbId;
    e.season = r.season;
    e.episode = r.episode;
    e.title = r.title;
    e.episodeTitle = r.episodeTitle;
    e.poster = r.poster;
    e.backdrop = r.backdrop;
    e.still = r.still;
    e.imdbId = r.imdbId;
    e.positionMs = ended ? duration : onTv ? onTv->positionMs : m_playback.positionMs;
    e.durationMs = duration;
    e.updatedAt = QDateTime::currentMSecsSinceEpoch();
    e.lastStream = r.stream;
    App &app = App::instance();
    app.progress()->save(e);
    if (e.finished() && m_smartHandled != e.key) {
        m_smartHandled = e.key;
        app.autoDownloads().episodeFinished(r);
    }
    if (flush) {
        app.progress()->flush();
        app.sync()->progressChanged(e, handOff);
    }
}

// --- Controls --------------------------------------------------------------------------------

void PlayerController::togglePause()
{
    if (!m_mpv) return;
    if (m_castingHere) {
        m_cast.togglePause();
        return;
    }
    const bool wasPlaying = !m_playback.paused;
    m_mpv->command({"cycle", "pause"});
    // Pausing is a moment worth saving (and telling the Stremio account).
    if (wasPlaying) saveProgress();
}

void PlayerController::seekBy(int s) { seekTo(double((tv() ? tv()->positionMs : m_playback.positionMs) + s * 1000LL)); }

void PlayerController::seekTo(double msValue)
{
    if (!m_mpv) return;
    const qint64 from = m_playback.positionMs;
    const qint64 duration = tv() && tv()->durationMs > 0 ? tv()->durationMs : m_playback.durationMs;
    // A download of only the rest of the video has nothing before minPositionMs.
    const qint64 floor = m_status.request ? m_status.request->minPositionMs : 0;
    const qint64 target = std::clamp<qint64>(qint64(msValue), floor, std::max(floor, duration > 0 ? duration - 500 : LLONG_MAX));
    if (m_castingHere) {
        m_cast.seek(target);
        return;
    }
    m_mpv->command({"seek", seconds(target), "absolute"});
    m_playback.positionMs = target;
    Q_EMIT playbackChanged();
    if (m_status.request && m_status.request->type == Media::Type::Tv) {
        m_introLearner.onSeek(from, target, QDateTime::currentMSecsSinceEpoch());
        m_introTimer.start();
    }
}

void PlayerController::setVolume(int volume)
{
    if (!m_mpv) return;
    m_mpv->set("volume", QString::number(std::clamp(volume, 0, 100)));
    if (m_playback.muted && volume > 0) m_mpv->set("mute", "no");
}

void PlayerController::changeVolume(int delta) { setVolume(m_playback.volume + delta); }

void PlayerController::toggleMute()
{
    if (m_mpv) m_mpv->command({"cycle", "mute"});
}

void PlayerController::setSpeed(double speed)
{
    if (m_mpv) m_mpv->set("speed", QString::number(speed));
}

bool PlayerController::playRestOnline(PlaybackRequest request)
{
    // A download of only the rest of the video that can't open (it guessed wrong where in the file
    // the position is, so it hit the hole): the source it was downloaded from, from the same place.
    if (request.minPositionMs <= 0) return false;
    const auto download = App::instance().downloads()->get(request.progressKey());
    if (!download || !download->stream.playable(App::instance().torrents()->available())) return false;
    qInfo() << "player: the partial download didn't open, playing its source instead";
    request.stream = download->stream;
    request.minPositionMs = 0;
    if (m_playback.positionMs > 0) request.startPositionMs = m_playback.positionMs;
    begin(request);
    return true;
}

void PlayerController::retry()
{
    if (!m_status.request) return;
    PlaybackRequest r = *m_status.request;
    if (m_playback.positionMs > 0) r.startPositionMs = m_playback.positionMs;
    begin(r);
}

// --- Nobody sharing it ------------------------------------------------------------------------

/**
 * Shows "nobody is sharing this" once a torrent has been loading for kNoPeersMs without a single
 * peer (from a magnet, it can't even get the file list then), and hides it when one shows up.
 */
void PlayerController::watchPeers()
{
    if (!m_watchPeers) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool loading = !m_status.preparing.isEmpty() || m_playback.buffering;
    const bool waiting = loading && m_status.error.isEmpty() && !m_castingHere && (!m_status.torrent || m_status.torrent->peers == 0);
    if (!waiting) m_noPeersSince = now;
    const bool show = waiting && !m_noPeersHidden && !m_switching && now - m_noPeersSince >= kNoPeersMs;
    if (show == m_status.noPeers) return;
    m_status.noPeers = show;
    changed();
}

void PlayerController::keepWaiting()
{
    m_noPeersHidden = true;
    m_status.noPeers = false;
    changed();
}

void PlayerController::tryAnotherStream()
{
    if (!m_status.request || m_switching) return;
    const PlaybackRequest request = *m_status.request;
    m_switching = true;
    m_noPeersHidden = true;
    const QString id = StreamFallback::identity(request.stream);
    if (!id.isEmpty()) m_tried.insert(id);
    const qint64 position = m_playback.positionMs > 0 ? m_playback.positionMs : request.startPositionMs;
    // The source being left stops reporting: its load can't clear "Looking for another stream…".
    ++m_generation;
    m_status.noPeers = false;
    m_status.torrent.reset();
    m_status.preparing = Strings::get("player_finding_other_stream");
    changed();
    QPointer<PlayerController> self(this);
    Async::launch([self, request, position, tried = m_tried]() -> QCoro::Task<void> {
        std::optional<StreamOption> other;
        try {
            other = co_await findOtherStream(request, tried);
        } catch (...) {
        }
        if (!self) co_return;
        self->m_switching = false;
        // Something else started meanwhile (the next episode, another source from the list).
        const auto &current = self->m_status.request;
        if (!current || current->progressKey() != request.progressKey() || !(current->stream == request.stream)) co_return;
        if (!other) {
            self->m_status.preparing.clear();
            self->m_status.error = Strings::get("player_error_no_other_stream");
            self->changed();
            co_return;
        }
        PlaybackRequest next = request;
        next.stream = other->saved;
        next.startPositionMs = position;
        self->begin(next);
    });
}

QCoro::Task<std::optional<StreamOption>> PlayerController::findOtherStream(PlaybackRequest request, QSet<QString> tried)
{
    const QString id = request.stremioId();
    if (id.isEmpty()) co_return std::nullopt;
    App &app = App::instance();
    const QList<StreamOption> found = co_await askAddons(request.stremioType(), id, kOtherStreamMs);
    const bool torrents = app.torrents()->available();
    QHash<QString, Swarm> swarms;
    if (torrents) {
        QStringList hashes;
        for (const StreamOption &o : found)
            if (!o.saved.infoHash.isEmpty()) hashes.append(o.saved.infoHash);
        swarms = co_await Async::orDefault(app.trackers().scrape(hashes));
    }
    co_return StreamFallback::next(StreamFallback::withLiveSeeds(found, swarms), request.stream, tried, torrents);
}

// --- Audio and subtitles ---------------------------------------------------------------------

/** Per-title choice first, then the global setting. */
void PlayerController::applyLanguagePreferences(const PlaybackRequest &request)
{
    App &app = App::instance();
    const Settings &settings = app.settings()->current();
    const TrackPref pref = app.progress()->trackPref(request.type, request.tmdbId).value_or(TrackPref{});
    const QString audio = !pref.audio.isNull() ? pref.audio : settings.audioLanguage;
    m_subtitleLanguage = !pref.subtitle.isNull() ? pref.subtitle : settings.subtitleLanguage;
    m_savedSubtitle = m_subtitleLanguage.isEmpty() ? std::nullopt : pref.subtitleChoice;
    m_mpv->set("alang", audio);
    // Subtitles are picked here once the file's tracks are known.
    m_mpv->set("sid", "no");
    m_mpv->set("secondary-sid", "no");
    applySubtitleDelay(pref.subtitleDelay && pref.subtitleDelay->video == request.progressKey() ? pref.subtitleDelay->ms : 0);
    m_status.intro = request.type == Media::Type::Tv ? pref.intro : std::nullopt;
    m_status.introUsed = false;
    if (!pref.secondSubtitle.isEmpty()) autoSecondSubtitle(pref.secondSubtitle);
}

/**
 * Once per file: the subtitle last used on this title, else the best track of the file in the
 * title's language (full over forced, Latin American Spanish over Castilian), else the best one
 * from the subtitle addons.
 */
void PlayerController::applyPreferredSubtitles()
{
    if (m_autoSubtitlesDone || !m_mpv) return;
    m_autoSubtitlesDone = true;
    QList<MpvTrack> embedded;
    for (const MpvTrack &t : m_mpv->tracks())
        if (t.type == QLatin1String("sub") && !t.external) embedded.append(t);
    if (restoreSubtitle(embedded)) return;
    const QString lang = m_subtitleLanguage;
    if (lang.isEmpty()) return;
    std::optional<MpvTrack> best;
    int bestScore = INT_MAX;
    for (const MpvTrack &t : embedded) {
        if (!Languages::matches(t.lang, lang)) continue;
        const QString text = (t.lang + " " + t.title).toLower();
        static const QRegularExpression separators(QStringLiteral("[ ()\\[\\]-]"));
        const QStringList words = text.split(separators, Qt::SkipEmptyParts);
        int score = 0;
        if (t.forced || text.contains("forced") || text.contains("forzad")) score += 10;
        if (lang == QLatin1String("es") && !(text.contains("419") || text.contains("latin") || words.contains("lat"))) score += 1;
        if (words.contains("sdh") || words.contains("cc")) score += 2;
        if (score < bestScore) {
            bestScore = score;
            best = t;
        }
    }
    if (!best) {
        autoExternalSubtitle(lang);
        return;
    }
    m_mpv->set("sid", QString::number(best->id));
    refreshTracks();
}

bool PlayerController::restoreSubtitle(const QList<MpvTrack> &embedded)
{
    if (!m_savedSubtitle || !m_status.request) return false;
    const SubtitleChoice saved = *m_savedSubtitle;
    const PlaybackRequest &request = *m_status.request;
    const QString video = request.progressKey();
    if (!saved.externalUrl.isEmpty()) {
        if (saved.video != video) return false;
        QString url = saved.externalUrl;
        if (request.isLocal())
            if (const auto d = App::instance().downloads()->get(video))
                for (const SavedSubtitle &s : d->subtitles)
                    if (s.source == saved.externalUrl) url = s.url;
        selectExternal({saved.externalId, url, saved.language}, true);
        return true;
    }
    std::optional<MpvTrack> match;
    for (const MpvTrack &t : embedded)
        if (t.lang == saved.language && t.title == saved.label) { match = t; break; }
    if (!match && saved.video == video && saved.index.isValid() && saved.index.toInt() >= 0 && saved.index.toInt() < embedded.size()) match = embedded[saved.index.toInt()];
    if (!match) return false;
    m_mpv->set("sid", QString::number(match->id));
    refreshTracks();
    return true;
}

void PlayerController::autoExternalSubtitle(const QString &lang)
{
    if (!m_status.request) return;
    const QString key = m_status.request->progressKey();
    QPointer<PlayerController> self(this);
    Async::launch([self, lang, key]() -> QCoro::Task<void> {
        if (!self) co_return;
        const QList<StremioSubtitle> subs = co_await self->fetchExternalSubtitles();
        if (!self || self->m_userPickedText || !self->m_status.request || self->m_status.request->progressKey() != key) co_return;
        for (const StremioSubtitle &s : subs)
            if (Languages::matches(s.lang, lang)) {
                self->selectExternal(s, true);
                co_return;
            }
    });
}

void PlayerController::refreshTracks()
{
    if (!m_mpv) return;
    m_status.tracks = m_mpv->tracks();
    changed();
}

void PlayerController::selectAudio(int trackId)
{
    if (!m_mpv || !m_status.request) return;
    m_mpv->set("aid", QString::number(trackId));
    for (const MpvTrack &t : m_status.tracks)
        if (t.id == trackId && t.type == QLatin1String("audio")) {
            const QString iso = Languages::toIso2(t.lang);
            if (!iso.isEmpty()) App::instance().progress()->updateTrackPref(m_status.request->type, m_status.request->tmdbId, [&](TrackPref &p) { p.audio = iso; });
        }
    refreshTracks();
}

/** A track of the file picked by hand; its position among the file's subtitles is remembered. */
void PlayerController::selectEmbeddedSubtitle(int trackId)
{
    if (!m_mpv || !m_status.request) return;
    m_userPickedText = true;
    m_mpv->set("sid", QString::number(trackId));
    QList<MpvTrack> embedded;
    for (const MpvTrack &t : m_status.tracks)
        if (t.type == QLatin1String("sub") && !t.external) embedded.append(t);
    const auto it = std::find_if(embedded.begin(), embedded.end(), [&](const MpvTrack &t) { return t.id == trackId; });
    if (it == embedded.end()) return;
    SubtitleChoice choice;
    choice.video = m_status.request->progressKey();
    choice.language = it->lang;
    choice.label = it->title;
    choice.index = int(it - embedded.begin());
    rememberChoice(*m_status.request, choice, Languages::toIso2(it->lang));
    m_status.externalOn.reset();
    refreshTracks();
}

void PlayerController::subtitlesOff()
{
    if (!m_status.request) return;
    m_userPickedText = true;
    m_subtitleLanguage = "";
    m_savedSubtitle.reset();
    if (m_mpv) m_mpv->set("sid", "no");
    applySubtitleDelay(0);
    App::instance().progress()->updateTrackPref(m_status.request->type, m_status.request->tmdbId, [](TrackPref &p) {
        p.subtitle = QStringLiteral("");
        p.subtitleChoice.reset();
        p.subtitleDelay.reset();
    });
    m_status.externalOn.reset();
    refreshTracks();
}

StremioSubtitle PlayerController::subFrom(const QVariantMap &map) { return {map.value("id").toString(), map.value("url").toString(), map.value("lang").toString()}; }
QVariantMap PlayerController::subMap(const StremioSubtitle &s) { return {{"id", s.id}, {"url", s.url}, {"lang", s.lang}}; }

void PlayerController::selectExternalSubtitle(const QVariantMap &sub) { selectExternal(subFrom(sub), false); }

void PlayerController::selectExternal(const StremioSubtitle &sub, bool automatic)
{
    if (!m_mpv || !m_status.request) return;
    m_mpv->command({"sub-add", playablePath(sub.url), "select", Languages::label(sub.lang) + " · internet", Languages::toIso2(sub.lang)});
    if (!automatic) m_userPickedText = true;
    SubtitleChoice choice;
    choice.video = m_status.request->progressKey();
    choice.externalUrl = App::instance().downloads()->subtitleSource(sub.url);
    choice.externalId = sub.id;
    choice.language = sub.lang;
    rememberChoice(*m_status.request, choice, automatic ? QString() : Languages::toIso2(sub.lang));
    m_status.externalOn = sub;
    changed();
    QTimer::singleShot(800, this, &PlayerController::refreshTracks);
}

void PlayerController::rememberChoice(const PlaybackRequest &request, const SubtitleChoice &choice, const QString &language)
{
    const bool same = m_savedSubtitle && m_savedSubtitle->externalUrl == choice.externalUrl && m_savedSubtitle->language == choice.language && m_savedSubtitle->label == choice.label;
    m_savedSubtitle = choice;
    if (!language.isNull()) m_subtitleLanguage = language;
    if (!same && m_status.subtitleDelayMs != 0) applySubtitleDelay(0);
    App::instance().progress()->updateTrackPref(request.type, request.tmdbId, [&](TrackPref &p) {
        if (!language.isNull()) p.subtitle = language;
        p.subtitleChoice = choice;
        if (!same) p.subtitleDelay.reset();
    });
}

void PlayerController::applySubtitleDelay(qint64 ms)
{
    if (m_mpv) m_mpv->set("sub-delay", seconds(ms));
    m_status.subtitleDelayMs = ms;
    changed();
}

void PlayerController::setSubtitleDelay(double msValue)
{
    if (!m_status.request) return;
    const qint64 value = std::clamp<qint64>(qint64(msValue), -60'000, 60'000);
    applySubtitleDelay(value);
    const QString key = m_status.request->progressKey();
    App::instance().progress()->updateTrackPref(m_status.request->type, m_status.request->tmdbId, [&](TrackPref &p) {
        if (value == 0) p.subtitleDelay.reset();
        else p.subtitleDelay = SubtitleShift{key, value};
    });
}

/** Subtitles from the addons (and those saved with a download), fetched once per file. */
QCoro::Task<QList<StremioSubtitle>> PlayerController::fetchExternalSubtitles()
{
    QPointer<PlayerController> self(this);
    if (m_status.externalSubs) co_return *m_status.externalSubs;
    while (m_fetchingSubs) {
        co_await Async::sleep(100);
        if (!self) co_return {};
        if (m_status.externalSubs) co_return *m_status.externalSubs;
    }
    if (!m_status.request) co_return {};
    const PlaybackRequest request = *m_status.request;
    App &app = App::instance();
    QList<StremioSubtitle> local;
    if (request.isLocal())
        if (const auto d = app.downloads()->get(request.progressKey()))
            for (int i = 0; i < d->subtitles.size(); ++i) local.append({"local" + QString::number(i), d->subtitles[i].url, d->subtitles[i].lang});
    const QString id = request.stremioId();
    if (id.isEmpty()) {
        m_status.externalSubs = local;
        changed();
        co_return local;
    }
    m_fetchingSubs = true;
    m_status.loadingSubs = true;
    changed();
    const QList<StremioSubtitle> online = co_await Async::orDefault(app.addons().subtitles(request.stremioType(), id));
    if (!self) co_return {};
    m_fetchingSubs = false;
    QSet<QString> sources;
    for (const StremioSubtitle &s : local) sources.insert(app.downloads()->subtitleSource(s.url));
    QList<StremioSubtitle> all = local;
    for (const StremioSubtitle &s : online)
        if (!sources.contains(s.url)) all.append(s);
    QList<StremioSubtitle> unique;
    QSet<QString> urls;
    for (const StremioSubtitle &s : all)
        if (!urls.contains(s.url)) {
            urls.insert(s.url);
            unique.append(s);
        }
    const QString preferred = m_subtitleLanguage;
    std::stable_sort(unique.begin(), unique.end(), [&](const StremioSubtitle &a, const StremioSubtitle &b) {
        return Languages::matches(a.lang, preferred) && !Languages::matches(b.lang, preferred);
    });
    if (m_status.request && m_status.request->progressKey() == request.progressKey()) {
        m_status.externalSubs = unique;
        m_status.loadingSubs = false;
        changed();
    }
    co_return unique;
}

void PlayerController::addSubtitleFile(const QString &path)
{
    if (!m_mpv || !m_status.request) return;
    m_mpv->command({"sub-add", path, "select", QFileInfo(path).fileName()});
    m_userPickedText = true;
    m_status.externalOn.reset();
    refreshTracks();
    changed();
}

void PlayerController::loadExternalSubtitles()
{
    QPointer<PlayerController> self(this);
    Async::launch([self]() -> QCoro::Task<void> {
        if (self) co_await self->fetchExternalSubtitles();
    });
}

void PlayerController::selectSecondSubtitle(const QVariant &value)
{
    if (!m_status.request) return;
    std::optional<StremioSubtitle> sub;
    if (value.isValid() && !value.isNull() && value.canConvert<QVariantMap>()) sub = subFrom(value.toMap());
    App::instance().progress()->updateTrackPref(m_status.request->type, m_status.request->tmdbId, [&](TrackPref &p) {
        if (!sub) p.secondSubtitle = QString();
        else {
            const QString iso = Languages::toIso2(sub->lang);
            p.secondSubtitle = iso.isEmpty() ? sub->lang : iso;
        }
    });
    showSecond(sub);
}

void PlayerController::showSecond(const std::optional<StremioSubtitle> &sub)
{
    if (!m_mpv) return;
    m_status.second = sub;
    changed();
    if (!sub) {
        m_mpv->set("secondary-sid", "no");
        return;
    }
    QSet<int> before;
    for (const MpvTrack &t : m_mpv->tracks())
        if (t.type == QLatin1String("sub")) before.insert(t.id);
    // "auto": added without replacing the main subtitle; then made the secondary one.
    m_mpv->command({"sub-add", playablePath(sub->url), "auto", Languages::label(sub->lang) + " · 2", Languages::toIso2(sub->lang)});
    const QString url = sub->url;
    QTimer::singleShot(1'500, this, [this, before, url] {
        if (!m_mpv) return;
        std::optional<MpvTrack> added;
        for (const MpvTrack &t : m_mpv->tracks())
            if (t.type == QLatin1String("sub") && !before.contains(t.id)) { added = t; break; }
        if (!m_status.second || m_status.second->url != url) return;
        if (!added) {
            m_status.second.reset();
            changed();
            return;
        }
        m_mpv->set("secondary-sid", QString::number(added->id));
        refreshTracks();
    });
}

void PlayerController::autoSecondSubtitle(const QString &language)
{
    if (!m_status.request) return;
    const QString key = m_status.request->progressKey();
    QPointer<PlayerController> self(this);
    Async::launch([self, language, key]() -> QCoro::Task<void> {
        if (!self) co_return;
        const QList<StremioSubtitle> subs = co_await self->fetchExternalSubtitles();
        if (!self || !self->m_status.request || self->m_status.request->progressKey() != key || self->m_status.second) co_return;
        const QString main = self->m_savedSubtitle ? self->m_savedSubtitle->externalUrl : QString();
        for (const StremioSubtitle &s : subs)
            if (Languages::matches(s.lang, language) && App::instance().downloads()->subtitleSource(s.url) != main) {
                self->showSecond(s);
                co_return;
            }
    });
}

QString PlayerController::trackLabel(const QVariantMap &t) const
{
    const QString lang = t.value("lang").toString();
    const QString title = t.value("title").toString();
    const QString name = !lang.isEmpty() ? Languages::label(lang) : Strings::get("tracks_generic") + " " + QString::number(t.value("id").toInt());
    QStringList parts{name};
    if (!title.trimmed().isEmpty() && title != name) parts.append(title);
    if (t.value("forced").toBool()) parts.append(Strings::get("tracks_forced"));
    return parts.join(" · ");
}

// --- Look and sound --------------------------------------------------------------------------

/** Subtitle style and sound effects from Settings (the same choices as on Android). */
void PlayerController::applyLook()
{
    if (!m_mpv) return;
    MpvItem *m = m_mpv;
    const Settings &s = App::instance().settings()->current();
    m->set("sub-color", s.subtitleColor == "yellow" ? "#FFE45C" : s.subtitleColor == "cyan" ? "#7DE3FF" : "#FFFFFF");
    m->set("sub-font-size", QString::number(int(52 * s.subtitleScale)));
    m->set("sub-font", s.subtitleFont == "serif" ? "Georgia" : "Segoe UI");
    m->set("sub-bold", s.subtitleFont == "bold" ? "yes" : "no");
    if (s.subtitleEdge == "box") {
        m->set("sub-border-style", "opaque-box");
        m->set("sub-back-color", "#B3000000");
        m->set("sub-border-size", "0");
        m->set("sub-shadow-offset", "0");
    } else if (s.subtitleEdge == "shadow") {
        m->set("sub-border-style", "outline-and-shadow");
        m->set("sub-border-size", "0");
        m->set("sub-shadow-offset", "3");
        m->set("sub-shadow-color", "#C0000000");
    } else {
        m->set("sub-border-style", "outline-and-shadow");
        m->set("sub-border-size", "3");
        m->set("sub-border-color", "#FF000000");
        m->set("sub-shadow-offset", "0");
    }
    m->set("sub-pos", s.subtitlePosition == "low" ? "98" : s.subtitlePosition == "high" ? "84" : "94");
    // Sound: night mode evens loud and quiet parts, dialogue lifts voices, boost adds gain.
    QStringList filters;
    if (s.nightMode) filters.append("acompressor=threshold=-28dB:ratio=6:attack=8:release=200:makeup=8");
    if (s.dialogueBoost) {
        filters.append("equalizer=f=150:t=o:w=2:g=-4");
        filters.append("equalizer=f=2500:t=o:w=1.6:g=5");
    }
    if (s.volumeBoost > 100) filters.append("volume=volume=" + QString::number(s.volumeBoost / 100.0));
    // The boosted sound must not clip.
    if (s.volumeBoost > 100 || s.nightMode) filters.append("alimiter=limit=0.97");
    m->set("af", filters.isEmpty() ? QString() : "lavfi=[" + filters.join(',') + "]");
}

void PlayerController::setSound(const QString &name, const QVariant &value) { App::instance().settings()->set(name, value); }

// --- Skip intro ------------------------------------------------------------------------------

void PlayerController::saveIntro(const IntroSkip &intro)
{
    if (!m_status.request || m_status.request->type != Media::Type::Tv) return;
    App::instance().progress()->updateTrackPref(m_status.request->type, m_status.request->tmdbId, [&](TrackPref &p) { p.intro = intro; });
    m_status.intro = intro;
    changed();
}

void PlayerController::skipIntro()
{
    if (!m_status.intro || !m_mpv) return;
    const qint64 duration = m_playback.durationMs > 0 ? m_playback.durationMs : LLONG_MAX;
    const qint64 target = std::min(m_playback.positionMs + m_status.intro->lengthMs, duration - 1'000);
    m_mpv->command({"seek", seconds(target), "absolute"});
    m_status.introUsed = true;
    changed();
}

// --- Next episode ----------------------------------------------------------------------------

void PlayerController::maybePrefetchNext()
{
    if (!m_status.request || !m_status.hasNext || m_status.nextUp || m_prefetching) return;
    if (m_playback.durationMs <= 0 || m_playback.durationMs - m_playback.positionMs > kPrefetchBeforeEndMs) return;
    m_prefetching = true;
    const PlaybackRequest request = *m_status.request;
    QPointer<PlayerController> self(this);
    Async::launch([self, request]() -> QCoro::Task<void> {
        if (!self) co_return;
        std::optional<PlaybackRequest> next;
        try {
            next = co_await self->findNext(request);
        } catch (...) {
        }
        if (!self || !self->m_status.request || self->m_status.request->progressKey() != request.progressKey()) co_return;
        if (!next) {
            self->m_status.hasNext = false;
            self->changed();
            co_return;
        }
        self->m_status.nextUp = next;
        self->changed();
        if (next->stream.url.isEmpty() && !next->stream.infoHash.isEmpty()) {
            try {
                // Started now, so the next episode begins at once.
                const TorrentStream torrent = co_await App::instance().torrents()->open(next->stream);
                if (self) self->m_preparedTorrent = QPair<QString, TorrentStream>(next->stream.infoHash.toLower(), torrent);
            } catch (...) {
            }
        }
    });
}

void PlayerController::playNext()
{
    if (!m_status.request) return;
    const PlaybackRequest request = *m_status.request;
    const bool nearEnd = m_playback.durationMs > 0 && m_playback.positionMs > m_playback.durationMs * 0.9;
    if (m_status.nextUp) {
        const PlaybackRequest next = *m_status.nextUp;
        saveProgress(nearEnd);
        begin(next);
        return;
    }
    if (m_advancing) return;
    m_advancing = true;
    saveProgress(nearEnd);
    m_status.preparing = Strings::get("player_finding_next");
    m_status.error.clear();
    changed();
    if (m_mpv) m_mpv->set("pause", "yes");
    QPointer<PlayerController> self(this);
    Async::launch([self, request]() -> QCoro::Task<void> {
        if (!self) co_return;
        std::optional<PlaybackRequest> next;
        try {
            next = co_await self->findNext(request);
        } catch (...) {
        }
        if (!self) co_return;
        self->m_advancing = false;
        if (!next) {
            const bool ended = self->m_status.ended;
            self->m_status.preparing.clear();
            self->m_status.hasNext = false;
            self->m_status.error = ended ? Strings::get("player_error_no_more_episodes") : QString();
            self->changed();
            if (!ended && self->m_mpv) self->m_mpv->set("pause", "no");
            co_return;
        }
        self->begin(*next);
    });
}

QCoro::Task<std::optional<PlaybackRequest>> PlayerController::findNext(PlaybackRequest request)
{
    if (!request.season.isValid() || !request.episode.isValid()) co_return std::nullopt;
    const int season = request.season.toInt(), episode = request.episode.toInt();
    App &app = App::instance();
    for (const DownloadItem &d : app.downloads()->list()) {
        if (d.type != Media::Type::Tv || d.tmdbId != request.tmdbId || d.localFile().isEmpty()) continue;
        if ((d.season.toInt() == season && d.episode.toInt() == episode + 1) || (d.season.toInt() == season + 1 && d.episode.toInt() == 1)) {
            const auto p = app.progress()->get(d.id);
            co_return d.playback(p && !p->finished() ? p->positionMs : 0);
        }
    }
    if (request.imdbId.isEmpty()) co_return std::nullopt;
    Metadata &meta = app.meta();
    std::optional<Episode> next;
    for (const Episode &e : co_await meta.season(request.tmdbId, season))
        if (e.number == episode + 1) next = e;
    if (!next) {
        const Details details = co_await meta.details(Media::Type::Tv, request.tmdbId);
        for (const SeasonInfo &s : details.seasons)
            if (s.number > season) {
                const QList<Episode> eps = co_await meta.season(request.tmdbId, s.number);
                if (!eps.isEmpty()) next = eps.first();
                break;
            }
    }
    if (!next || !next->released()) co_return std::nullopt;

    const QList<StreamOption> found = co_await askAddons(QStringLiteral("series"), QStringLiteral("%1:%2:%3").arg(request.imdbId).arg(next->season).arg(next->number), 25'000);

    const bool torrents = app.torrents()->available();
    QList<StreamOption> playable;
    for (const StreamOption &o : found)
        if (o.kind == Stream::Kind::Direct || (o.kind == Stream::Kind::Torrent && torrents)) playable.append(o);
    const SavedStream &previous = request.stream;
    std::optional<StreamOption> pick;
    auto first = [&](auto pred) { for (const StreamOption &o : playable) if (pred(o)) return std::optional(o); return std::optional<StreamOption>(); };
    if (!previous.bingeGroup.isEmpty()) pick = first([&](const StreamOption &o) { return o.saved.bingeGroup == previous.bingeGroup; });
    if (!pick) pick = first([&](const StreamOption &o) { return o.addonName == previous.addonName && o.saved.label == previous.label; });
    if (!pick) pick = first([&](const StreamOption &o) { return o.addonName == previous.addonName; });
    if (!pick && !playable.isEmpty()) pick = playable.first();
    if (!pick) co_return std::nullopt;
    const auto p = app.progress()->get(ProgressEntry::makeKey(Media::Type::Tv, request.tmdbId, next->season, next->number));
    PlaybackRequest out = request;
    out.season = next->season;
    out.episode = next->number;
    out.episodeTitle = next->name;
    out.still = next->stillPath;
    out.stream = pick->saved;
    out.startPositionMs = p && !p->finished() ? p->positionMs : 0;
    co_return out;
}

QCoro::Task<QList<StreamOption>> PlayerController::askAddons(QString type, QString id, int timeoutMs)
{
    struct Gather { QList<StreamOption> found; bool done = false; };
    auto gather = std::make_shared<Gather>();
    auto cancelled = std::make_shared<bool>(false);
    App::instance().addons().streams(type, id,
        [gather](const AddonStreams &s) { if (s.state == AddonStreams::State::Loaded) gather->found += s.streams; },
        [gather] { gather->done = true; }, cancelled);
    const qint64 until = QDateTime::currentMSecsSinceEpoch() + timeoutMs;
    while (!gather->done && QDateTime::currentMSecsSinceEpoch() < until) co_await Async::sleep(200);
    *cancelled = true;
    co_return gather->found;
}

// --- Sleep timer -----------------------------------------------------------------------------

void PlayerController::setSleepTimer(int minutes)
{
    m_sleepTimer.stop();
    m_status.stoppedByTimer = false;
    if (minutes == 0) m_status.sleep.reset();
    else if (minutes < 0) m_status.sleep = Sleep{true, 0, 0};
    else {
        m_status.sleep = Sleep{false, QDateTime::currentMSecsSinceEpoch() + minutes * 60'000LL, minutes};
        m_sleepTimer.start(minutes * 60'000);
    }
    changed();
}

/** Lowers the volume over a few seconds, then pauses. */
void PlayerController::fallAsleep()
{
    if (!m_mpv) return;
    const int volume = m_playback.volume;
    auto step = std::make_shared<int>(0);
    auto timer = new QTimer(this);
    timer->setInterval(500);
    connect(timer, &QTimer::timeout, this, [this, timer, step, volume] {
        if (!m_mpv || m_playback.paused || ++*step > 16) {
            timer->deleteLater();
            if (m_mpv) {
                m_mpv->set("pause", "yes");
                m_mpv->set("volume", QString::number(volume));
            }
            saveProgress();
            m_status.sleep.reset();
            changed();
            return;
        }
        m_mpv->set("volume", QString::number(int(volume * (1.0 - *step / 16.0))));
    });
    timer->start();
}

// --- Play on a TV ----------------------------------------------------------------------------

void PlayerController::castTo(const QString &udn)
{
    if (!m_status.request || m_currentUrl.isEmpty()) return;
    const QList<DlnaDevice> devices = m_cast.devices();
    const auto it = std::find_if(devices.begin(), devices.end(), [&](const DlnaDevice &d) { return d.udn == udn; });
    if (it == devices.end()) return;
    if (m_mpv) m_mpv->set("pause", "yes");
    m_castingHere = true;
    QPointer<PlayerController> self(this);
    Async::launch([self, device = *it]() -> QCoro::Task<void> {
        if (self) co_await self->castNow(device);
    });
}

QCoro::Task<void> PlayerController::castNow(DlnaDevice device)
{
    QPointer<PlayerController> self(this);
    const PlaybackRequest request = *m_status.request;
    const QString url = m_currentUrl;
    const qint64 position = m_playback.positionMs;
    std::optional<QList<SubtitleCue>> subtitles;
    try {
        subtitles = co_await subtitleForTv();
    } catch (...) {
    }
    if (!self || !m_castingHere || m_currentUrl != url) co_return;
    CastMedia media;
    media.mime = CastManager::mimeFor(request.stream.filename.isEmpty() ? url : request.stream.filename);
    if (url.startsWith(QLatin1String("file:")))
        media.source = {LanServer::Item::Kind::LocalFile, {}, {}, QUrl(url).toLocalFile(), {}, media.mime};
    else
        media.source = {LanServer::Item::Kind::Upstream, url, request.stream.headers, {}, {}, media.mime};
    media.title = request.displaySubtitle().isEmpty() ? request.title : request.title + " · " + request.displaySubtitle();
    media.startMs = position;
    media.subtitles = subtitles;
    media.image = request.poster.isEmpty() ? request.still : request.poster;
    co_await m_cast.start(device, media);
}

void PlayerController::stopCasting()
{
    if (!m_castingHere) return;
    m_castingHere = false;
    // Saved first, from the TV's position.
    const qint64 position = m_cast.state() ? m_cast.state()->positionMs : 0;
    if (m_cast.state() && m_cast.state()->durationMs > 0) {
        m_castingHere = true;
        saveProgress();
        m_castingHere = false;
    }
    m_cast.stop();
    if (!m_mpv) return;
    if (position > 0) m_mpv->command({"seek", seconds(position), "absolute"});
    m_mpv->set("pause", "no");
}

/** The internet subtitle on screen (with its sync shift), for the TV. */
QCoro::Task<std::optional<QList<SubtitleCue>>> PlayerController::subtitleForTv()
{
    if (!m_status.externalOn) co_return std::nullopt;
    const QString url = m_status.externalOn->url;
    const qint64 shift = m_status.subtitleDelayMs;
    QByteArray bytes;
    if (url.startsWith(QLatin1String("file:"))) {
        QFile file(QUrl(url).toLocalFile());
        if (!file.open(QIODevice::ReadOnly)) co_return std::nullopt;
        bytes = file.readAll();
    } else {
        bytes = co_await Http::instance().get(QUrl(url));
    }
    QList<SubtitleCue> cues = SubtitleFile::parse(SubtitleFile::decode(bytes));
    if (cues.isEmpty()) co_return std::nullopt;
    for (SubtitleCue &c : cues) {
        c.startMs = std::max<qint64>(0, c.startMs + shift);
        c.endMs = std::max<qint64>(0, c.endMs + shift);
    }
    co_return cues;
}

QVariantMap PlayerController::cast() const
{
    QVariantList devices;
    for (const DlnaDevice &d : m_cast.devices()) devices.append(QVariantMap{{"udn", d.udn}, {"name", d.name}});
    QVariant state;
    if (const auto &s = m_cast.state()) {
        state = QVariantMap{{"name", s->device.name}, {"connecting", s->connecting}, {"playing", s->playing}, {"loading", s->loading},
            {"positionMs", double(s->positionMs)}, {"durationMs", double(s->durationMs)}, {"failed", s->failed}};
    }
    return {{"devices", devices}, {"searching", m_cast.searching()}, {"here", m_castingHere}, {"state", state}};
}

// --- Closing ---------------------------------------------------------------------------------

void PlayerController::close()
{
    saveProgress();
    m_media.hide();
    m_introLearner.finish();
    if (m_castingHere) {
        m_castingHere = false;
        m_cast.stop();
    }
    m_cast.stopDiscovery();
    m_currentUrl.clear();
    m_watchPeers = false;
    m_poll.stop();
    m_sleepTimer.stop();
    ++m_generation;
    TorrentEngine *torrents = App::instance().torrents();
    if (m_torrentId >= 0) {
        const int id = m_torrentId;
        Async::launch([torrents, id]() { return torrents->close(id); });
    }
    if (m_preparedTorrent) {
        const int id = m_preparedTorrent->second.torrentId;
        Async::launch([torrents, id]() { return torrents->close(id); });
    }
    m_torrentId = -1;
    m_torrentHave.clear();
    m_playback.loaded.clear();
    m_preparedTorrent.reset();
    m_status = Status{};
    changed();
}

// --- For QML ---------------------------------------------------------------------------------

QVariantMap PlayerController::status() const
{
    const Status &s = m_status;
    QVariantList tracks;
    for (const MpvTrack &t : s.tracks) tracks.append(t.toMap());
    QVariant external;
    if (s.externalSubs) {
        QVariantList list;
        for (const StremioSubtitle &sub : *s.externalSubs) list.append(subMap(sub));
        external = list;
    }
    QVariant sleep;
    if (s.sleep) {
        const qint64 left = std::max<qint64>(0, (s.sleep->endsAt - QDateTime::currentMSecsSinceEpoch()) / 60'000);
        sleep = QVariantMap{{"endOfVideo", s.sleep->endOfVideo}, {"minutes", s.sleep->minutes}, {"minutesLeft", left}};
    }
    QVariant torrent;
    if (s.torrent) torrent = QVariantMap{{"downloadBps", double(s.torrent->downloadBps)}, {"peers", s.torrent->peers}, {"progress", s.torrent->progress}};
    QVariantMap request;
    if (s.request) {
        request = Json::toMap(*s.request);
        request.insert("displaySubtitle", s.request->displaySubtitle());
    }
    QVariant nextUp;
    if (s.nextUp) {
        QVariantMap n = Json::toMap(*s.nextUp);
        n.insert("displaySubtitle", s.nextUp->displaySubtitle());
        nextUp = n;
    }
    return {
        {"request", s.request ? QVariant(request) : QVariant()},
        {"preparing", s.preparing},
        {"error", s.error},
        {"torrent", torrent},
        {"externalSubs", external},
        {"loadingSubs", s.loadingSubs},
        {"hasNext", s.hasNext},
        {"nextUp", nextUp},
        {"ended", s.ended},
        {"subtitleDelayMs", double(s.subtitleDelayMs)},
        {"sleep", sleep},
        {"stoppedByTimer", s.stoppedByTimer},
        {"intro", s.intro ? QVariant(Json::toMap(*s.intro)) : QVariant()},
        {"introUsed", s.introUsed},
        {"introVisible", s.intro && !s.introUsed && IntroLearner::inWindow(*s.intro, m_playback.positionMs)},
        {"second", s.second ? QVariant(subMap(*s.second)) : QVariant()},
        {"tracks", tracks},
        {"externalOn", s.externalOn ? QVariant(subMap(*s.externalOn)) : QVariant()},
        {"canHandOff", canHandOff()},
        {"noPeers", s.noPeers},
        {"noPeersSeconds", int(kNoPeersMs / 1000)},
    };
}

QVariantList PlayerController::loadedRanges() const
{
    if (!m_mpv || m_playback.durationMs <= 0) return {};
    // A file on this computer is all there.
    if (m_currentUrl.startsWith(QLatin1String("file:")) || QFileInfo(m_currentUrl).isAbsolute()) return {QVariant(QVariantList{0.0, 1.0})};
    QList<QPair<double, double>> ranges = m_torrentHave;
    const double seconds = m_playback.durationMs / 1000.0;
    const QJsonObject cache = QJsonDocument::fromJson(m_mpv->get("demuxer-cache-state").toUtf8()).object();
    for (const QJsonValue &v : cache["seekable-ranges"].toArray()) {
        const QJsonObject r = v.toObject();
        ranges.append({std::clamp(r["start"].toDouble() / seconds, 0.0, 1.0), std::clamp(r["end"].toDouble() / seconds, 0.0, 1.0)});
    }
    std::sort(ranges.begin(), ranges.end());
    // Joined where they touch or nearly (a gap under 0.2% doesn't show), at most a couple hundred.
    double gap = 0.002;
    QList<QPair<double, double>> merged;
    do {
        merged.clear();
        for (const auto &r : ranges) {
            if (r.second <= r.first) continue;
            if (!merged.isEmpty() && r.first <= merged.last().second + gap) merged.last().second = std::max(merged.last().second, r.second);
            else merged.append(r);
        }
        gap *= 2;
    } while (merged.size() > 200);
    QVariantList out;
    for (const auto &r : merged) out.append(QVariant(QVariantList{r.first, r.second}));
    return out;
}

QVariantMap PlayerController::playback() const
{
    const Playback &p = m_playback;
    return {
        {"positionMs", double(p.positionMs)},
        {"durationMs", double(p.durationMs)},
        {"paused", p.paused},
        {"buffering", p.buffering},
        {"volume", p.volume},
        {"muted", p.muted},
        {"speed", p.speed},
        {"loaded", p.loaded},
    };
}
