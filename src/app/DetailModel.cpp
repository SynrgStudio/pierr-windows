#include "DetailModel.h"

#include "App.h"
#include "Async.h"
#include "Downloads.h"
#include "EpisodeCalendar.h"
#include "Http.h"
#include "Json.h"
#include "Metadata.h"
#include "StreamFallback.h"
#include "Strings.h"
#include "TorrentEngine.h"

#include <QDateTime>
#include <QJsonObject>
#include <QPointer>
#include <QTimer>

namespace {
/** With a good stream in hand, the automatic choice waits this long for the other addons. */
constexpr int kAutoSoonMs = 5'000;
/** And never longer than this. */
constexpr int kAutoLatestMs = 12'000;
/** Once every addon answered, how long the automatic choice waits for the trackers' live counts. */
constexpr int kScrapeWaitMs = 4'000;

template<class T> T fromMap(const QVariantMap &map) { return Json::fromObject<T>(QJsonObject::fromVariantMap(map)); }
}

QVariantMap StreamTarget::toMap() const
{
    return {{"season", season}, {"episode", episode}, {"episodeTitle", episodeTitle}, {"still", still}};
}

StreamTarget StreamTarget::fromMap(const QVariantMap &map)
{
    StreamTarget t;
    const QVariant s = map.value("season"), e = map.value("episode");
    if (s.isValid() && !s.isNull() && s.toInt() >= 0) t.season = s.toInt();
    if (e.isValid() && !e.isNull() && e.toInt() >= 0) t.episode = e.toInt();
    t.episodeTitle = map.value("episodeTitle").toString();
    t.still = map.value("still").toString();
    return t;
}

DetailModel::DetailModel(QObject *parent) : QObject(parent)
{
    App &app = App::instance();
    connect(app.progress(), &ProgressRepository::changed, this, &DetailModel::progressChanged);
    connect(app.watchlist(), &WatchlistRepository::changed, this, &DetailModel::listChanged);
    connect(app.episodes(), &EpisodeCalendar::changed, this, &DetailModel::listChanged);
    connect(app.progress(), &ProgressRepository::changed, this, &DetailModel::listChanged);
    connect(app.downloads(), &Downloads::changed, this, &DetailModel::downloadsChanged);
}

DetailModel::~DetailModel()
{
    if (m_streamsCancelled) *m_streamsCancelled = true;
}

void DetailModel::componentComplete()
{
    m_type = Media::fromName(m_typeName);
    if (const auto preview = App::instance().preview(m_type, m_id)) {
        Details d;
        d.item = *preview;
        m_details = d;
        m_partial = true;
    }
    load();
}

void DetailModel::load()
{
    m_error.clear();
    Q_EMIT stateChanged();
    QPointer<DetailModel> self(this);
    const Media::Type type = m_type;
    const int id = m_id;
    Async::launch([self, type, id]() -> QCoro::Task<void> {
        Metadata &meta = App::instance().meta();
        Details details;
        try {
            details = co_await meta.details(type, id);
        } catch (const HttpError &e) {
            if (!self) co_return;
            self->m_error = e.text.isEmpty() ? Strings::get("detail_no_connection") : e.text;
            self->m_details.reset();
            self->m_partial = false;
            Q_EMIT self->stateChanged();
            co_return;
        }
        if (!self) co_return;
        self->m_details = details;
        self->m_partial = false;
        Q_EMIT self->stateChanged();
        Q_EMIT self->progressChanged();
        Q_EMIT self->listChanged();

        if (details.recommendations.isEmpty()) {
            Async::launch([self, details]() -> QCoro::Task<void> {
                const QList<MediaItem> recs = co_await Async::orDefault(App::instance().meta().recommendations(details));
                if (!self || recs.isEmpty() || !self->m_details) co_return;
                self->m_details->recommendations = recs;
                Q_EMIT self->stateChanged();
            });
        }
        if (type == Media::Type::Movie && !self->m_saga) {
            Async::launch([self, details, id]() -> QCoro::Task<void> {
                const auto saga = co_await App::instance().meta().saga(details);
                if (!self || !saga) co_return;
                if (std::any_of(saga->parts.begin(), saga->parts.end(), [id](const MediaItem &m) { return m.id == id; })) {
                    self->m_saga = saga;
                    Q_EMIT self->stateChanged();
                }
            });
        }
        self->loadRemoteWatched(details);
        if (type == Media::Type::Tv) {
            auto has = [&](int s) { return std::any_of(details.seasons.begin(), details.seasons.end(), [s](const SeasonInfo &x) { return x.number == s; }); };
            const auto last = self->latest();
            int season = -1;
            if (self->m_initialSeason >= 0 && has(self->m_initialSeason)) season = self->m_initialSeason;
            else if (last && last->season.isValid() && has(last->season.toInt())) season = last->season.toInt();
            else if (!details.seasons.isEmpty()) season = details.seasons.first().number;
            if (season >= 0) self->selectSeason(season);
        }
        if (self->m_autoplay) {
            self->m_autoplay = false;
            self->playMain();
        }
    });
}

void DetailModel::loadRemoteWatched(Details details)
{
    if (details.imdbId.isEmpty()) return;
    QPointer<DetailModel> self(this);
    Async::launch([self, details]() -> QCoro::Task<void> {
        App &app = App::instance();
        const auto remote = co_await app.sync()->remoteWatched(details.item.type, details.imdbId);
        if (!self || !remote) co_return;
        self->m_remote = remote;
        Q_EMIT self->progressChanged();
        // Finished here before marks reached the account (or while signed out): fill them in there.
        QStringList missing;
        for (const ProgressEntry &e : self->progressMap()) {
            if (!e.finished()) continue;
            if (details.item.type == Media::Type::Movie) {
                if (!remote->movie) missing = {details.imdbId};
            } else if (e.season.isValid() && e.episode.isValid()) {
                const QString video = QStringLiteral("%1:%2:%3").arg(details.imdbId).arg(e.season.toInt()).arg(e.episode.toInt());
                if (!remote->videos.contains(video)) missing.append(video);
            }
        }
        if (!missing.isEmpty()) app.sync()->setWatched(details.item.type, details.imdbId, details.item.title, details.item.posterPath, missing, true, false);
    });
}

QMap<QString, ProgressEntry> DetailModel::progressMap() const
{
    QMap<QString, ProgressEntry> out;
    for (const ProgressEntry &e : App::instance().progress()->forTitle(m_type, m_id)) out.insert(e.key, e);
    return out;
}

std::optional<ProgressEntry> DetailModel::latest() const
{
    std::optional<ProgressEntry> best;
    for (const ProgressEntry &e : progressMap())
        if (!best || e.updatedAt > best->updatedAt) best = e;
    return best;
}

MarkTitle DetailModel::markTitle() const
{
    const Details &d = *m_details;
    return {m_type, m_id, d.imdbId, d.item.title, d.item.posterPath, d.item.backdropPath, d.runtime};
}

void DetailModel::setEpisodesWatched(const QVariantList &episodes, bool watched)
{
    if (!m_details) return;
    QList<MarkVideo> videos;
    QSet<QString> ids;
    for (const QVariant &v : episodes) {
        const Episode ep = fromMap<Episode>(v.toMap());
        if (!ep.released()) continue;
        videos.append({ep.season, ep.number, ep.name, ep.stillPath, ep.runtime});
        if (!m_details->imdbId.isEmpty()) ids.insert(QStringLiteral("%1:%2:%3").arg(m_details->imdbId).arg(ep.season).arg(ep.number));
    }
    App::instance().marks().set(markTitle(), videos, watched);
    if (m_remote) {
        if (watched) m_remote->videos.unite(ids);
        else m_remote->videos.subtract(ids);
    }
    Q_EMIT progressChanged();
}

void DetailModel::setMovieWatched(bool watched)
{
    if (!m_details) return;
    App::instance().marks().set(markTitle(), {MarkVideo{}}, watched);
    if (m_remote) m_remote->movie = watched;
    Q_EMIT progressChanged();
}

void DetailModel::toggleAlerts()
{
    const QVariant on = alerts();
    if (!on.isValid()) return;
    App::instance().episodes()->setMuted(m_id, m_details ? m_details->imdbId : QString(), on.toBool());
}

void DetailModel::selectSeason(int number)
{
    if (m_season == number && m_episodes) return;
    m_season = number;
    m_episodes.reset();
    Q_EMIT stateChanged();
    const int request = ++m_seasonRequest;
    QPointer<DetailModel> self(this);
    const int id = m_id;
    Async::launch([self, id, number, request]() -> QCoro::Task<void> {
        const QList<Episode> episodes = co_await Async::orDefault(App::instance().meta().season(id, number));
        if (!self || request != self->m_seasonRequest) co_return;
        self->m_episodes = episodes;
        Q_EMIT self->stateChanged();
    });
}

void DetailModel::toggleWatchlist()
{
    if (!m_details) return;
    App &app = App::instance();
    const bool added = app.watchlist()->toggle(m_details->item, m_details->imdbId);
    app.sync()->watchlistChanged(m_details->item, m_details->imdbId, added);
}

void DetailModel::download(const QVariantMap &targetMap, const QVariantMap &saved)
{
    if (const auto item = downloadItem(targetMap, saved)) App::instance().downloads()->add(*item);
}

void DetailModel::sendDownload(const QVariantMap &device, const QVariantMap &targetMap, const QVariantMap &saved)
{
    const auto item = downloadItem(targetMap, saved);
    if (!item) return;
    const QString deviceId = device.value("id").toString();
    const QString name = device.value("name").toString();
    Async::launch([item = *item, deviceId, name]() -> QCoro::Task<void> {
        bool sent = true;
        try {
            co_await App::instance().devices()->send(deviceId, item);
        } catch (...) {
            sent = false;
        }
        // Outlives the page: the window's toast.
        Q_EMIT App::instance().notice(Strings::get(sent ? "devices_sent" : "devices_send_failed", {name}));
    });
}

std::optional<DownloadItem> DetailModel::downloadItem(const QVariantMap &targetMap, const QVariantMap &saved) const
{
    if (!m_details) return std::nullopt;
    const StreamTarget target = StreamTarget::fromMap(targetMap);
    DownloadItem item;
    item.id = ProgressEntry::makeKey(m_type, m_id, target.season, target.episode);
    item.type = m_type;
    item.tmdbId = m_id;
    item.imdbId = m_details->imdbId;
    item.season = target.season;
    item.episode = target.episode;
    item.title = m_details->item.title;
    item.episodeTitle = target.episodeTitle;
    item.poster = m_details->item.posterPath;
    item.backdrop = m_details->item.backdropPath;
    item.still = target.still;
    item.stream = fromMap<SavedStream>(saved);
    return item;
}

void DetailModel::playDownloaded(const QVariantMap &map)
{
    const DownloadItem item = fromMap<DownloadItem>(map);
    const auto entry = App::instance().progress()->get(item.id);
    closeStreams();
    play(item.playback(entry && !entry->finished() && entry->positionMs > 30'000 ? entry->positionMs : 0));
}

void DetailModel::play(const PlaybackRequest &request) { Q_EMIT playRequest(Json::toMap(request)); }

bool DetailModel::playable(const SavedStream &saved) const { return saved.playable(App::instance().torrents()->available()); }

void DetailModel::playMain()
{
    if (m_partial) {
        m_autoplay = true; // runs as soon as the full details arrive
        return;
    }
    QPointer<DetailModel> self(this);
    Async::launch([self]() -> QCoro::Task<void> {
        if (!self) co_return;
        const auto target = co_await self->mainTarget();
        if (!self || !target) co_return;
        App &app = App::instance();
        const QString key = ProgressEntry::makeKey(self->m_type, self->m_id, target->season, target->episode);
        const auto entry = app.progress()->get(key);
        if (const auto local = app.downloads()->local(key)) {
            self->play(local->playback(entry && !entry->finished() && entry->positionMs > 30'000 ? entry->positionMs : 0));
            co_return;
        }
        if (entry && entry->lastStream && !entry->finished() && entry->positionMs > 0 && self->playable(*entry->lastStream)) {
            if (const auto request = self->playbackRequest(*target, *entry->lastStream)) {
                self->play(*request);
                co_return;
            }
        }
        // Started elsewhere (another device through the account, or a version that kept no source):
        // "Continue" still continues, with the best source by the user's rules, and "Let me choose"
        // stays one click away.
        const bool resuming = entry && !entry->finished() && entry->positionMs > 30'000;
        self->openStreamsFor(*target, resuming || app.settings()->current().autoPlayBest);
    });
}

void DetailModel::chooseSource()
{
    QPointer<DetailModel> self(this);
    Async::launch([self]() -> QCoro::Task<void> {
        if (!self) co_return;
        const auto target = co_await self->mainTarget();
        if (self && target) self->openStreamsFor(*target, false);
    });
}

bool DetailModel::resumesDirectly() const
{
    const auto last = latest();
    return last && last->lastStream && !last->finished() && last->positionMs > 0 && playable(*last->lastStream);
}

QCoro::Task<std::optional<StreamTarget>> DetailModel::mainTarget()
{
    if (m_type == Media::Type::Movie) co_return StreamTarget{};
    if (!m_details) co_return std::nullopt;
    const Details details = *m_details;
    const auto last = latest();
    QPointer<DetailModel> self(this);
    if (last && last->season.isValid() && last->episode.isValid()) {
        const int season = last->season.toInt(), episode = last->episode.toInt();
        if (!last->finished()) co_return co_await episodeTarget(season, episode);
        const QList<Episode> eps = co_await Async::orDefault(App::instance().meta().season(details.item.id, season));
        if (!self) co_return std::nullopt;
        for (const Episode &e : eps)
            if (e.number == episode + 1) co_return StreamTarget{e.season, e.number, e.name, e.stillPath};
        for (const SeasonInfo &s : details.seasons)
            if (s.number > season) co_return co_await episodeTarget(s.number, 1);
        co_return co_await episodeTarget(season, episode);
    }
    if (details.seasons.isEmpty()) co_return std::nullopt;
    co_return co_await episodeTarget(details.seasons.first().number, 1);
}

QCoro::Task<StreamTarget> DetailModel::episodeTarget(int season, int episode)
{
    StreamTarget t{season, episode, {}, {}};
    for (const Episode &e : co_await Async::orDefault(App::instance().meta().season(m_id, season)))
        if (e.number == episode) {
            t.episodeTitle = e.name;
            t.still = e.stillPath;
        }
    co_return t;
}

void DetailModel::openEpisode(const QVariantMap &map)
{
    const Episode ep = fromMap<Episode>(map);
    const StreamTarget target{ep.season, ep.number, ep.name, ep.stillPath};
    App &app = App::instance();
    const bool automatic = app.settings()->current().autoPlayBest;
    if (automatic) {
        if (const auto local = app.downloads()->local(ProgressEntry::makeKey(m_type, m_id, ep.season, ep.number))) {
            playDownloaded(Json::toMap(*local));
            return;
        }
    }
    openStreamsFor(target, automatic);
}

void DetailModel::downloadSeason()
{
    if (!m_details || !m_episodes || m_seasonBusy) return;
    m_seasonBusy = true;
    Q_EMIT seasonBusyChanged();
    const Details details = *m_details;
    const QList<Episode> episodes = *m_episodes;
    const auto previous = lastStreamOfTitle();
    QPointer<DetailModel> self(this);
    // On the app's side: leaving the page doesn't stop it.
    Async::launch([self, details, episodes, previous]() -> QCoro::Task<void> {
        std::optional<AutoDownloads::SeasonResult> result;
        try {
            result = co_await App::instance().autoDownloads().downloadSeason(details, episodes, previous);
        } catch (...) {
        }
        QString text;
        if (!result) text = Strings::get("detail_no_connection");
        else if (result->queued == 0 && result->missing == 0) text = Strings::get("detail_season_nothing");
        else {
            text = Strings::plural("detail_season_queued", result->queued, {result->queued});
            if (result->missing > 0) text += " · " + Strings::plural("detail_season_missing", result->missing, {result->missing});
        }
        // Said even if the page was closed meanwhile.
        Q_EMIT App::instance().notice(text);
        if (!self) co_return;
        self->m_seasonBusy = false;
        Q_EMIT self->seasonBusyChanged();
    });
}

std::optional<SavedStream> DetailModel::lastStreamOfTitle() const
{
    std::optional<ProgressEntry> best;
    for (const ProgressEntry &e : progressMap())
        if (e.lastStream && !e.lastStream->url.startsWith(QLatin1String("file:")) && (!best || e.updatedAt > best->updatedAt)) best = e;
    if (!best) return std::nullopt;
    return best->lastStream;
}

QString DetailModel::mainLabel() const
{
    const auto last = latest();
    if (!last) return Strings::get("detail_play_now");
    if (m_type == Media::Type::Movie) return last->finished() ? Strings::get("detail_watch_again") : Strings::get("detail_resume_movie", {last->remainingMin()});
    if (last->season.isValid() && !last->finished())
        return Strings::get("detail_resume_episode", {Strings::get("common_episode_code", {last->season.toInt(), last->episode.toInt()})});
    if (last->season.isValid()) return Strings::get("detail_next_episode");
    return Strings::get("detail_play_now");
}

void DetailModel::openStreams(const QVariantMap &target, bool automatic) { openStreamsFor(StreamTarget::fromMap(target), automatic); }

void DetailModel::openStreamsFor(const StreamTarget &target, bool automatic)
{
    if (!m_details) return;
    if (m_streamsCancelled) *m_streamsCancelled = true;
    App &app = App::instance();
    const QString key = ProgressEntry::makeKey(m_type, m_id, target.season, target.episode);
    StreamsUi ui{target, {}, app.progress()->get(key), {}, automatic};
    const QString imdb = m_details->imdbId;
    if (imdb.isEmpty()) {
        ui.error = Strings::get("streams_error_no_imdb");
        ui.automatic = false;
        m_streams = ui;
        Q_EMIT streamsChanged();
        return;
    }
    m_streams = ui;
    Q_EMIT streamsChanged();
    const QString stremioId = target.season.isValid() ? QStringLiteral("%1:%2:%3").arg(imdb).arg(target.season.toInt()).arg(target.episode.toInt()) : imdb;
    const qint64 opened = QDateTime::currentMSecsSinceEpoch();
    auto cancelled = std::make_shared<bool>(false);
    m_streamsCancelled = cancelled;
    QPointer<DetailModel> self(this);
    // Slow addons don't hold the automatic choice for long: after a few seconds the best so far plays.
    if (automatic) {
        QTimer::singleShot(kAutoSoonMs, this, [self, cancelled, target, opened] { if (self && !*cancelled) self->autoPick(target, opened, false); });
        QTimer::singleShot(kAutoLatestMs, this, [self, cancelled, target, opened] { if (self && !*cancelled) self->autoPick(target, opened, true); });
    }
    app.addons().streams(Media::stremio(m_type), stremioId, [self, target, opened, cancelled](const AddonStreams &update) {
        if (!self || !self->m_streams || !(self->m_streams->target == target)) return;
        auto &groups = self->m_streams->groups;
        auto it = std::find_if(groups.begin(), groups.end(), [&](const AddonStreams &g) { return g.addon.transportUrl == update.addon.transportUrl; });
        if (it != groups.end()) *it = update;
        else groups.append(update);
        Q_EMIT self->streamsChanged();
        self->scrapeLiveSeeds(update, target, opened, cancelled);
        self->autoPick(target, opened, false);
    }, [self, target, opened, cancelled] {
        if (!self || *cancelled) return;
        Async::launch([self, target, opened, cancelled]() -> QCoro::Task<void> {
            // The live counts take about a second: the automatic choice waits for them, briefly.
            const qint64 until = QDateTime::currentMSecsSinceEpoch() + kScrapeWaitMs;
            while (self && !*cancelled && self->m_streams && self->m_streams->scrapesInFlight > 0 && QDateTime::currentMSecsSinceEpoch() < until)
                co_await Async::sleep(100);
            if (!self || *cancelled) co_return;
            self->autoPick(target, opened, true);
            if (self->m_streams && self->m_streams->groups.isEmpty()) {
                self->m_streams->error = Strings::get("streams_error_no_addons");
                Q_EMIT self->streamsChanged();
            }
        });
    }, cancelled);
}

void DetailModel::scrapeLiveSeeds(const AddonStreams &update, const StreamTarget &target, qint64 opened, std::shared_ptr<bool> cancelled)
{
    if (update.state != AddonStreams::State::Loaded || !m_streams || !App::instance().torrents()->available()) return;
    QStringList hashes;
    for (const StreamOption &o : update.streams) {
        const QString hash = o.saved.infoHash;
        if (hash.isEmpty() || m_streams->scraped.contains(hash)) continue;
        m_streams->scraped.insert(hash);
        hashes.append(hash);
    }
    if (hashes.isEmpty()) return;
    ++m_streams->scrapesInFlight;
    QPointer<DetailModel> self(this);
    Async::launch([self, hashes, target, opened, cancelled]() -> QCoro::Task<void> {
        const QHash<QString, Swarm> swarms = co_await Async::orDefault(App::instance().trackers().scrape(hashes));
        if (!self || *cancelled || !self->m_streams || !(self->m_streams->target == target)) co_return;
        --self->m_streams->scrapesInFlight;
        if (!swarms.isEmpty()) {
            self->m_streams->swarms.insert(swarms);
            Q_EMIT self->streamsChanged();
        }
        self->autoPick(target, opened, false);
    });
}

void DetailModel::autoPick(const StreamTarget &target, qint64 opened, bool force)
{
    if (!m_streams || !m_streams->automatic || !(m_streams->target == target)) return;
    const auto &groups = m_streams->groups;
    const bool done = !groups.isEmpty() && std::none_of(groups.begin(), groups.end(), [](const AddonStreams &g) { return g.state == AddonStreams::State::Loading; });
    // A torrent's seeds as they are now, once the trackers answered: wait for them unless forced.
    if (!force && m_streams->scrapesInFlight > 0) return;
    QList<StreamOption> options;
    for (const AddonStreams &g : groups)
        if (g.state == AddonStreams::State::Loaded) options += g.streams;
    options = StreamFallback::withLiveSeeds(options, m_streams->swarms);
    App &app = App::instance();
    const auto previous = m_type == Media::Type::Tv ? lastStreamOfTitle() : std::nullopt;
    const auto best = StreamRules::pick(options, app.settings()->current(), app.torrents()->available(), previous);
    const bool waited = QDateTime::currentMSecsSinceEpoch() - opened >= kAutoSoonMs;
    if (!done && !force && !(waited && best)) return;
    if (!best) {
        m_streams->automatic = false;
        Q_EMIT streamsChanged();
        return;
    }
    const auto request = playbackRequest(target, best->saved);
    if (!request) return;
    closeStreams();
    play(*request);
}

void DetailModel::cancelAuto()
{
    if (!m_streams) return;
    m_streams->automatic = false;
    Q_EMIT streamsChanged();
}

void DetailModel::closeStreams()
{
    if (m_streamsCancelled) *m_streamsCancelled = true;
    m_streams.reset();
    Q_EMIT streamsChanged();
}

void DetailModel::warmUp(const QVariantMap &saved) { App::instance().torrents()->warmUp(fromMap<SavedStream>(saved)); }

void DetailModel::pick(const QVariantMap &target, const QVariantMap &saved)
{
    const auto request = playbackRequest(StreamTarget::fromMap(target), fromMap<SavedStream>(saved));
    if (!request) return;
    closeStreams();
    play(*request);
}

std::optional<PlaybackRequest> DetailModel::playbackRequest(const StreamTarget &target, const SavedStream &stream) const
{
    if (!m_details) return std::nullopt;
    const auto previous = App::instance().progress()->get(ProgressEntry::makeKey(m_type, m_id, target.season, target.episode));
    PlaybackRequest r;
    r.type = m_type;
    r.tmdbId = m_id;
    r.imdbId = m_details->imdbId;
    r.season = target.season;
    r.episode = target.episode;
    r.title = m_details->item.title;
    r.episodeTitle = target.episodeTitle;
    r.poster = m_details->item.posterPath;
    r.backdrop = m_details->item.backdropPath;
    r.still = target.still;
    r.stream = stream;
    r.startPositionMs = previous && !previous->finished() && previous->positionMs > 30'000 ? previous->positionMs : 0;
    return r;
}

QString DetailModel::downloadLabel(const QVariantMap &map) const
{
    const DownloadItem item = fromMap<DownloadItem>(map);
    switch (item.status) {
    case Download::Status::Done: return Strings::get(item.type == Media::Type::Movie ? "detail_download_done_movie" : "detail_download_done");
    case Download::Status::Downloading: return Strings::get("detail_download_progress", {int(item.fraction() * 100)});
    case Download::Status::Queued: return Strings::get("detail_download_queued");
    case Download::Status::WaitingWifi: return Strings::get("detail_download_waiting_wifi");
    case Download::Status::Paused: return Strings::get("detail_download_paused");
    case Download::Status::Failed: return Strings::get("detail_download_failed");
    }
    return {};
}

QVariant DetailModel::detailsQml() const { return m_details ? QVariant(Json::toMap(*m_details)) : QVariant(); }
QVariant DetailModel::episodesQml() const { return m_episodes ? QVariant(Json::toList(*m_episodes)) : QVariant(); }
QVariant DetailModel::sagaQml() const { return m_saga ? QVariant(Json::toMap(*m_saga)) : QVariant(); }

QVariantMap DetailModel::progressQml() const
{
    QVariantMap out;
    const auto map = progressMap();
    for (auto it = map.begin(); it != map.end(); ++it) out.insert(it.key(), Json::toMap(it.value()));
    return out;
}

QStringList DetailModel::watchedQml() const
{
    QSet<QString> out;
    for (const ProgressEntry &e : progressMap())
        if (e.finished()) out.insert(e.key);
    if (m_remote) {
        if (m_remote->movie) out.insert(ProgressEntry::makeKey(m_type, m_id));
        for (const QString &video : m_remote->videos) {
            const QStringList parts = video.split(':');
            if (parts.size() < 3) continue;
            bool ok1 = false, ok2 = false;
            const int s = parts[parts.size() - 2].toInt(&ok1), e = parts.last().toInt(&ok2);
            if (ok1 && ok2) out.insert(ProgressEntry::makeKey(Media::Type::Tv, m_id, s, e));
        }
    }
    return QStringList(out.begin(), out.end());
}

bool DetailModel::inWatchlist() const { return App::instance().watchlist()->contains(m_type, m_id); }

QVariant DetailModel::alerts() const
{
    if (m_type != Media::Type::Tv) return {};
    if (!inWatchlist() && progressMap().isEmpty()) return {};
    return !App::instance().episodes()->isMuted(m_id);
}

QVariantMap DetailModel::downloadsQml() const
{
    QVariantMap out;
    for (const DownloadItem &d : App::instance().downloads()->list())
        if (d.type == m_type && d.tmdbId == m_id) out.insert(d.id, Json::toMap(d));
    return out;
}

bool DetailModel::torrentsReady() const { return App::instance().torrents()->available(); }

QVariant DetailModel::streamsQml() const
{
    if (!m_streams) return {};
    QVariantList groups;
    for (const AddonStreams &g : m_streams->groups) {
        const char *state = g.state == AddonStreams::State::Loading ? "loading" : g.state == AddonStreams::State::Loaded ? "loaded" : "failed";
        groups.append(QVariantMap{{"addon", Json::toMap(g.addon)}, {"state", state}, {"streams", Json::toList(g.streams)}, {"message", g.message}});
    }
    QVariantMap swarms;
    for (auto it = m_streams->swarms.begin(); it != m_streams->swarms.end(); ++it)
        swarms.insert(it.key(), QVariantMap{{"seeders", it->seeders}, {"leechers", it->leechers}});
    return QVariantMap{
        {"target", m_streams->target.toMap()},
        {"groups", groups},
        {"resume", m_streams->resume ? QVariant(Json::toMap(*m_streams->resume)) : QVariant()},
        {"error", m_streams->error},
        {"auto", m_streams->automatic},
        {"swarms", swarms},
    };
}
