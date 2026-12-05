#include "App.h"

#include "AddonRepository.h"
#include "Async.h"
#include "ChapterUpdates.h"
#include "Dropped.h"
#include "Handoff.h"
#include "Native.h"
#include "StremioAccount.h"
#include "Updater.h"
#include "JsonStore.h"
#include "Metadata.h"
#include "Progress.h"
#include "Settings.h"
#include "Strings.h"
#include "WatchLog.h"
#include "Watchlist.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDateTime>
#include <QDir>
#include <QMap>
#include <QPointer>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonObject>
#include <QUrl>
#include <QWindow>

App &App::instance()
{
    static App *app = new App();
    return *app;
}

App *App::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(&instance(), QJSEngine::CppOwnership);
    return &instance();
}

App::App(QObject *parent)
    : QObject(parent)
    , m_settings(new SettingsRepository(this))
    , m_progress(new ProgressRepository(this))
    , m_watchlist(new WatchlistRepository(this))
    , m_watchLog(new WatchLogRepository(this))
    , m_meta(std::make_unique<Metadata>(m_settings))
    , m_addons(std::make_unique<AddonRepository>(m_settings))
    , m_account(std::make_unique<StremioAccount>(m_settings, m_addons.get()))
    , m_sync(new StremioSync(m_account.get(), m_addons.get(), m_settings, m_progress, m_watchlist, m_meta.get(), this))
    , m_marks(std::make_unique<WatchedMarks>(m_progress, m_sync))
    , m_torrents(new TorrentEngine(this))
    , m_trackers(std::make_unique<TrackerScrape>())
    , m_downloads(new Downloads(m_settings, m_progress, m_addons.get(), m_torrents, this))
    , m_devices(new DeviceLink(m_account.get(), m_settings, m_downloads, this))
    , m_autoDownloads(std::make_unique<AutoDownloads>(m_downloads, m_addons.get(), m_meta.get(), m_settings, m_torrents))
    , m_episodes(new EpisodeCalendar(m_addons.get(), m_meta.get(), m_progress, m_watchlist, m_sync, this))
    , m_reading(new ReadingRepository(this))
    , m_comics(new ComicLibrary(m_reading, this))
    , m_suwayomi(new SuwayomiEngine(this))
    , m_tracking(new Tracking(m_settings, m_reading, this))
{
    connect(m_settings, &SettingsRepository::changed, this, &App::settingsChanged);
    connect(m_settings, &SettingsRepository::changed, this, [this] { Strings::instance().setLanguage(m_settings->current().appLanguage); });
    Strings::instance().setLanguage(m_settings->current().appLanguage);
    connect(m_progress, &ProgressRepository::changed, this, &App::handoffChanged);
    m_sync->setDevices(m_devices);
    connect(m_devices, &DeviceLink::received, this, &App::announceReceived);
}

namespace {
/** "Fight Club · 42:10" or "Breaking Bad · S1:E3 · 12:04". */
QString handoffLabel(const ProgressEntry &e)
{
    QStringList parts{e.title};
    if (e.season.isValid() && e.episode.isValid()) parts.append(Strings::get("common_episode_code", {e.season.toInt(), e.episode.toInt()}));
    parts.append(Handoff::clock(e.positionMs));
    return parts.join(QStringLiteral(" · "));
}
}

void App::applyStartWithWindows()
{
    const QString command = "\"" + QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) + "\" --tray";
    Native::setRunAtSignIn("Pierr", command, m_settings->current().startWithWindows);
}

QCoro::Task<void> App::checkEpisodes()
{
    if (!m_settings->current().episodeAlerts) co_return;
    QList<CalendarEpisode> fresh;
    try {
        fresh = co_await m_episodes->refresh(true);
    } catch (...) {
        co_return;
    }
    if (fresh.isEmpty()) co_return;
    // One per series, like Android; several series at once make one note (Windows shows one at a time).
    QMap<int, QList<CalendarEpisode>> bySeries;
    for (const CalendarEpisode &e : fresh) bySeries[e.tmdbId].append(e);
    if (bySeries.size() == 1) {
        QList<CalendarEpisode> list = bySeries.first();
        std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return std::pair(a.season, a.episode) < std::pair(b.season, b.episode); });
        const CalendarEpisode &first = list.first();
        const QString title = Strings::plural("alerts_new_episodes_title", int(list.size()), {QString::number(list.size()), first.show});
        QString text;
        if (list.size() == 1) {
            text = Strings::get("alerts_episode_label", {QString::number(first.season), QString::number(first.episode)});
            if (!first.name.isEmpty()) text += " — " + first.name;
        } else {
            QStringList codes;
            for (const CalendarEpisode &e : list) codes.append(Strings::get("common_episode_code", {QString::number(e.season), QString::number(e.episode)}));
            text = codes.join(", ");
        }
        Q_EMIT notify(title, text, {{"screen", "Detail"}, {"props", QVariantMap{{"mediaType", "Tv"}, {"tmdbId", first.tmdbId}, {"season", list.last().season}}}});
        co_return;
    }
    QStringList shows;
    for (const auto &list : bySeries) shows.append(list.size() == 1 ? list.first().show : QStringLiteral("%1 (%2)").arg(list.first().show).arg(list.size()));
    Q_EMIT notify(Strings::get("common_new_episodes"), shows.join(", "), {{"tab", "home"}});
}

QCoro::Task<void> App::checkHandoff()
{
    // Asks the account whether its library changed and pulls only then: downloads sent from
    // another device start (DeviceLink), and "Keep watching here" announces what was left
    // part-way on another device, once.
    const Settings &s = m_settings->current();
    if (m_checkingHandoff || s.stremioAuthKey.isEmpty() || !(s.handoffAlerts || s.receiveDownloads)) co_return;
    m_checkingHandoff = true;
    QPointer<App> self(this);
    try {
        co_await m_sync->pullIfChanged();
    } catch (...) {
    }
    if (!self) co_return;
    m_checkingHandoff = false;
    if (!m_settings->current().handoffAlerts) co_return;  // turned off meanwhile
    const auto entry = m_progress->handoff();
    if (!entry) co_return;
    const QString mark = entry->key + "@" + QString::number(entry->updatedAt);
    if (m_settings->current().handoffNotified == mark) co_return;
    m_settings->update([&](Settings &s) { s.handoffNotified = mark; });
    Q_EMIT notify(Strings::get("handoff_notification_title"), handoffLabel(*entry), {{"resume", entry->key}});
}

void App::checkChaptersSoon()
{
    QTimer::singleShot(2'000, this, [this] { Async::launch([this] { return checkChapters(); }); });
}

void App::checkChaptersIfStale()
{
    const qint64 hourAgo = QDateTime::currentMSecsSinceEpoch() - 3600'000;
    const auto &follows = m_reading->follows();
    if (std::any_of(follows.begin(), follows.end(), [&](const FollowedSeries &f) { return f.checkedAt < hourAgo; })) checkChaptersSoon();
}

QCoro::Task<void> App::checkChapters()
{
    if (m_checkingChapters) co_return;
    m_checkingChapters = true;
    QPointer<App> self(this);
    QList<QPair<FollowedSeries, int>> found;
    for (const FollowedSeries &f : m_reading->follows()) {
        const auto chapters = co_await ChapterUpdates::chapters(f);
        if (!self) co_return;
        if (!chapters) continue;
        const int added = m_reading->updateChapters(f.key, *chapters);
        if (added > 0) found.append({f, added});
    }
    m_checkingChapters = false;
    if (found.isEmpty() || !m_settings->current().chapterAlerts) co_return;
    if (found.size() == 1) {
        const auto &[f, added] = found.first();
        const auto server = m_reading->server(f.serverId);
        Q_EMIT notify(Strings::plural("reader_new_chapters_title", added, {added, f.title}), server ? server->name : QString(),
                      {{"screen", "Opds"}, {"props", QVariantMap{{"serverId", f.serverId}, {"url", f.url}}}});
        co_return;
    }
    QStringList names;
    for (const auto &[f, added] : found) names.append(QStringLiteral("%1 (%2)").arg(f.title).arg(added));
    Q_EMIT notify(Strings::get("reader_new_chapters"), names.join(", "), {{"tab", "read"}});
}

void App::announceFinished(const QString &downloadId)
{
    const auto item = m_downloads->get(downloadId);
    if (!item) return;
    QString label = item->title;
    if (item->season.isValid() && item->episode.isValid())
        label += " · " + Strings::get("common_episode_code", {item->season.toString(), item->episode.toString()});
    Q_EMIT notify(Strings::get("notif_ready_title"), label, {{"screen", "Downloads"}});
}

void App::announceReceived(const QList<DownloadItem> &items, const QString &from)
{
    // "Download on…" from another device: it is already downloading here.
    QStringList labels;
    for (const DownloadItem &item : items) {
        QString label = item.title;
        if (item.season.isValid() && item.episode.isValid())
            label += " · " + Strings::get("common_episode_code", {item.season.toString(), item.episode.toString()});
        labels.append(label);
    }
    const QString title = items.size() == 1 ? Strings::get("devices_received_title", {from})
                                            : Strings::plural("devices_received_many", int(items.size()), {QString::number(items.size()), from});
    Q_EMIT notify(title, labels.join(", "), {{"screen", "Downloads"}});
}

App::~App() = default;

QString App::version() const { return QStringLiteral(PIERR_VERSION); }

bool App::hasTmdbKey() const { return m_meta->hasKey(); }

bool App::torrentsAvailable() const { return m_torrents->available(); }

void App::startBackgroundWork()
{
    // Like opening the app on Android: the account, unfinished downloads, the episode calendar.
    Async::launch([this]() -> QCoro::Task<void> {
        co_await m_addons->seedDefaultsIfNeeded();
        m_sync->pullInBackground();
    });
    m_downloads->resumePending();
    if (m_settings->current().episodeAlerts) m_episodes->seed();
    // Notifications: finished downloads, and new episodes a minute in and every three hours.
    connect(m_downloads, &Downloads::finished, this, &App::announceFinished);
    m_episodeCheck = new QTimer(this);
    m_episodeCheck->setInterval(3 * 3600 * 1000);
    connect(m_episodeCheck, &QTimer::timeout, this, [this] { Async::launch([this] { return checkEpisodes(); }); });
    m_episodeCheck->start();
    QTimer::singleShot(60'000, this, [this] { Async::launch([this] { return checkEpisodes(); }); });
    // New chapters of the followed series: a few minutes in and every six hours.
    m_chapterCheck = new QTimer(this);
    m_chapterCheck->setInterval(6 * 3600 * 1000);
    connect(m_chapterCheck, &QTimer::timeout, this, [this] { Async::launch([this] { return checkChapters(); }); });
    m_chapterCheck->start();
    QTimer::singleShot(180'000, this, [this] { Async::launch([this] { return checkChapters(); }); });
    // The account (something left part-way on another device, downloads sent here): soon after the
    // start's pull, then every minute. It asks datastoreMeta (a few bytes) and pulls only on a change.
    m_handoffCheck = new QTimer(this);
    m_handoffCheck->setInterval(60'000);
    connect(m_handoffCheck, &QTimer::timeout, this, [this] { Async::launch([this] { return checkHandoff(); }); });
    m_handoffCheck->start();
    QTimer::singleShot(20'000, this, [this] { Async::launch([this] { return checkHandoff(); }); });
    connect(m_settings, &SettingsRepository::changed, this, &App::applyStartWithWindows);
    applyStartWithWindows();
    Updater::instance().checkInBackground();
    // The reader's folders may have changed while the app was closed.
    if (!m_reading->folders().isEmpty()) m_comics->rescan();
}

void App::putPreview(const MediaItem &item)
{
    if (item.id != 0) m_previews.insert(item.key(), item);
}

std::optional<MediaItem> App::preview(Media::Type type, int id) const
{
    auto it = m_previews.constFind(Media::tmdb(type) + ":" + QString::number(id));
    if (it == m_previews.constEnd()) return std::nullopt;
    return *it;
}

void App::rememberPreview(const QVariantMap &item) { putPreview(mediaItemFrom(item)); }

void App::prefetch(const QVariantMap &map)
{
    const MediaItem item = mediaItemFrom(map);
    if (item.id == 0) return;
    if (!m_previews.contains(item.key())) putPreview(item);
    Async::launch([this, item]() -> QCoro::Task<void> { co_await m_meta->details(item.type, item.id); });
}

void App::openUrl(const QString &url) const { QDesktopServices::openUrl(QUrl(url)); }

void App::writeAll() { StoreBase::writeAll(); }

QVariant App::handoff() const
{
    const auto entry = m_progress->handoff();
    if (!entry) return {};
    QVariantMap map = Json::toMap(*entry);
    map.insert("label", handoffLabel(*entry));
    return map;
}

void App::dismissHandoff(const QString &key) { m_progress->dismissHandoff(key); }

QVariant App::progressEntry(const QString &key) const
{
    const auto entry = m_progress->get(key);
    return entry ? QVariant(Json::toMap(*entry)) : QVariant();
}

void App::removeFromContinue(const QVariantMap &map)
{
    const ProgressEntry entry = Json::fromObject<ProgressEntry>(QJsonObject::fromVariantMap(map));
    m_progress->dismiss(Media::name(entry.type), entry.tmdbId);
    sync()->dismissed(entry);
}

QVariant App::resumeRequest(const QVariantMap &map) const
{
    const ProgressEntry entry = Json::fromObject<ProgressEntry>(QJsonObject::fromVariantMap(map));
    if (const auto local = m_downloads->local(entry.key)) {
        const qint64 start = PlaybackRequest::resume(entry, local->stream).startPositionMs;
        // A download of only the rest of the video can't play from before where it starts.
        if (start >= local->fromMs) return Json::toMap(local->playback(start));
    }
    if (entry.lastStream && entry.lastStream->playable(m_torrents->available())) return Json::toMap(PlaybackRequest::resume(entry, *entry.lastStream));
    return {};
}

QVariantMap App::dropped(const QList<QUrl> &urls, const QString &text)
{
    QStringList candidates;
    for (const QUrl &u : urls) candidates.append(u.isLocalFile() ? u.toLocalFile() : u.toString());
    if (candidates.isEmpty()) candidates = text.split(QLatin1Char(10), Qt::SkipEmptyParts);
    for (const QString &candidate : candidates) {
        const Dropped::Item item = Dropped::classify(candidate);
        PlaybackRequest request;
        request.type = Media::Type::Movie;
        request.title = item.title;
        switch (item.kind) {
        case Dropped::Kind::None: continue;
        case Dropped::Kind::Subtitle: return {{"kind", "subtitle"}, {"path", item.path}};
        case Dropped::Kind::Comic: return {{"kind", "comic"}, {"request", m_comics->fileRequest(item.path)}};
        case Dropped::Kind::Video:
            request.stream.url = QUrl::fromLocalFile(item.path).toString();
            request.stream.filename = QFileInfo(item.path).fileName();
            break;
        case Dropped::Kind::Torrent:
            if (!m_torrents->available()) return {{"kind", "none"}, {"reason", Strings::get("torrent_engine_missing")}};
            request.stream = item.stream;
            if (!item.path.isEmpty()) {
                QFile file(item.path);
                const QByteArray bytes = file.open(QIODevice::ReadOnly) ? file.read(64 << 20) : QByteArray();
                const Dropped::TorrentFile torrent = Dropped::parseTorrent(bytes);
                if (torrent.infoHash.isEmpty()) continue;
                // rqbit takes the file itself: no waiting for the metadata from peers.
                m_torrents->keepMetadata(torrent.infoHash, bytes);
                request.stream.infoHash = torrent.infoHash;
                request.stream.trackers = torrent.trackers;
                request.title = torrent.name.isEmpty() ? item.title : torrent.name;
            }
            if (request.title.isEmpty()) request.title = request.stream.infoHash.left(8);
            break;
        }
        return {{"kind", "video"}, {"request", Json::toMap(request)}};
    }
    return {{"kind", "none"}};
}

void App::placeWindow(QWindow *window, int x, int y, int width, int height) const
{
    if (window) window->setGeometry(x, y, width, height);
}

MediaItem mediaItemFrom(const QVariantMap &map)
{
    QVariantMap m = map;
    // QML gives the type as its name ("Movie"/"Tv"), the way Json writes it.
    return Json::fromObject<MediaItem>(QJsonObject::fromVariantMap(m));
}
