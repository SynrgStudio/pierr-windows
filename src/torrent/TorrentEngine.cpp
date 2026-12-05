#include "TorrentEngine.h"

#include "Http.h"
#include "Json.h"
#include "PieceRanges.h"
#include "Paths.h"
#include "Strings.h"
#include "WindowsJob.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QSaveFile>
#include <QTcpServer>
#include <QUrl>

#include <QCoro/QCoroNetworkReply>

namespace {
/**
 * Most Torrentio results carry no trackers; like Stremio, add well-known public ones. This is the
 * fallback: TrackerList keeps an up-to-date list once it could fetch one.
 */
const QStringList kDefaultTrackers = {
    "udp://tracker.opentrackr.org:1337/announce",
    "udp://open.demonii.com:1337/announce",
    "udp://open.stealth.si:80/announce",
    "udp://tracker.torrent.eu.org:451/announce",
    "udp://explodie.org:6969/announce",
    "udp://tracker.dler.org:6969/announce",
    "udp://tracker.qu.ax:6969/announce",
    "udp://tracker.theoks.net:6969/announce",
    "udp://open.tracker.cl:1337/announce",
    "udp://tracker-udp.gbitt.info:80/announce",
    "http://tracker.opentrackr.org:1337/announce",
};
const QSet<QString> kVideoExt = {"mkv", "mp4", "avi", "m4v", "webm", "mov", "ts", "m2ts", "wmv", "flv", "mpg", "mpeg"};
/** How long a warmed-up torrent runs if nobody plays it. */
constexpr int kWarmMs = 60'000;
/** At most this many warm at once: each one takes bandwidth from the others. */
constexpr int kMaxWarm = 2;
/** How long a fresh rqbit gets to find its first DHT nodes before torrents are added. */
constexpr int kDhtWaitMs = 8'000;

int freePort()
{
    QTcpServer server;
    server.listen(QHostAddress::LocalHost, 0);
    return server.serverPort();
}

qint64 dirSize(const QString &dir)
{
    qint64 total = 0;
    QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) total += it.nextFileInfo().size();
    return total;
}
}

TorrentEngine::TorrentEngine(QObject *parent)
    : QObject(parent)
    , m_outputDir(Paths::cache() + "/torrents")
    , m_stateDir(Paths::data() + "/torrent-state")
    , m_metadataDir(Paths::data() + "/torrent-state/metadata")
    , m_trackers(m_stateDir + "/trackers.txt", kDefaultTrackers,
                 [](QUrl url) -> QCoro::Task<QByteArray> { co_return co_await Http::instance().get(url, {}, 10'000); })
{
}

TorrentEngine::~TorrentEngine()
{
    if (m_process) m_process->kill();
}

bool TorrentEngine::available() const { return QFileInfo(Paths::appDir() + "/rqbit.exe").isFile(); }

QCoro::Task<int> TorrentEngine::ensureStarted()
{
    auto guard = co_await m_startLock.lock();
    if (m_port > 0 && m_process && m_process->state() == QProcess::Running) co_return m_port;
    if (!available()) throw HttpError(0, Strings::get("torrent_engine_missing"));
    Paths::ensure(m_outputDir);
    Paths::ensure(m_stateDir);
    pruneCache();
    // The DHT state it keeps between launches binds a fixed UDP port: with another rqbit running
    // (a second Pierr, another app), it starts without it.
    int port = co_await launch({});
    if (port <= 0 && m_log.join(QLatin1Char(' ')).contains(QLatin1String("persistent DHT"))) {
        // Its saved DHT port can fall in a range Windows reserves (Hyper-V and WSL move those at
        // boot: error 10013). Set that state aside and start again: rqbit picks and saves a new port.
        const QString dht = qEnvironmentVariable("LOCALAPPDATA") + "/rqbit/dht/cache/dht.json";
        QFile::remove(dht + ".old");
        if (QFile::rename(dht, dht + ".old")) {
            qInfo().noquote() << "torrent: rqbit's saved DHT port didn't work; starting with a new one";
            port = co_await launch({});
        }
    }
    if (port <= 0) port = co_await launch({"--disable-dht-persistence", "--listen-port", QString::number(freePort())});
    if (port > 0) qInfo().noquote() << "torrent: rqbit started, API on port" << port;
    if (port <= 0) {
        const QString why = m_error.isEmpty() ? Strings::get("torrent_unknown_error") : m_error;
        qWarning().noquote() << "torrent: rqbit did not start:" << why;
        throw HttpError(0, Strings::get("torrent_engine_not_started", {why}));
    }
    m_port = port;
    Async::launch([this]() -> QCoro::Task<void> { co_await m_trackers.refresh(); });
    // Ready to play means connected, not just answering: a magnet added before the DHT has any
    // nodes can wait for peers that never come (a play right after Pierr opens, like a handoff).
    const qint64 waitFrom = QDateTime::currentMSecsSinceEpoch();
    int nodes = 0;
    while (QDateTime::currentMSecsSinceEpoch() < waitFrom + kDhtWaitMs) {
        try {
            nodes = (co_await call("GET", "/dht/stats", {}, {}, 2'000))["routing_table_size"].toInt();
        } catch (...) {
        }
        if (nodes > 0) break;
        co_await Async::sleep(250);
    }
    qInfo().noquote() << "torrent: DHT has" << nodes << "nodes after waiting" << (QDateTime::currentMSecsSinceEpoch() - waitFrom) << "ms";
    co_return port;
}

QCoro::Task<int> TorrentEngine::launch(QStringList options)
{
    const int port = freePort();
    auto process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::readyRead, this, [this, process] {
        for (const QByteArray &line : process->readAll().split('\n')) {
            if (line.trimmed().isEmpty()) continue;
            m_log.append(QString::fromUtf8(line.trimmed()));
            // rqbit runs with -v warn: what it says is worth keeping in pierr.log.
            qInfo().noquote() << "rqbit:" << m_log.last();
        }
        while (m_log.size() > 40) m_log.removeFirst();
    });
    QStringList args = {"-v", "warn"};
    args += options;
    // Like Android: no session saved between launches (downloads re-add what they need).
    args += {"--http-api-listen-addr", QStringLiteral("127.0.0.1:%1").arg(port), "server", "start", "--disable-persistence", m_outputDir};
    process->start(Paths::appDir() + "/rqbit.exe", args);
    if (!process->waitForStarted(5'000)) {
        m_error = process->errorString();
        process->deleteLater();
        co_return -1;
    }
    WindowsJob::add(process->processId());
    // Ready when its API answers.
    const qint64 until = QDateTime::currentMSecsSinceEpoch() + 15'000;
    while (QDateTime::currentMSecsSinceEpoch() < until) {
        if (process->state() != QProcess::Running) break;
        const int status = co_await Http::instance().head(QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(port)), 2'000);
        if (status > 0 && status < 500) {
            if (m_process) m_process->deleteLater();
            m_process = process;
            co_return port;
        }
        co_await Async::sleep(100);
    }
    m_error = m_log.mid(std::max<qsizetype>(0, m_log.size() - 5)).join('\n');
    if (m_error.isEmpty()) m_error = QStringLiteral("rqbit did not start");
    process->kill();
    process->deleteLater();
    co_return -1;
}

void TorrentEngine::pruneCache()
{
    // The torrent cache: folders untouched for 2 days go, then oldest first above 12 GB.
    QDir out(m_outputDir);
    const QDateTime now = QDateTime::currentDateTime();
    QList<QFileInfo> dirs;
    for (const QFileInfo &d : out.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot)) {
        if (d.lastModified().msecsTo(now) > 48LL * 3600'000) {
            if (d.isDir()) QDir(d.absoluteFilePath()).removeRecursively();
            else QFile::remove(d.absoluteFilePath());
        } else dirs.append(d);
    }
    qint64 total = 0;
    for (const QFileInfo &d : dirs) total += d.isDir() ? dirSize(d.absoluteFilePath()) : d.size();
    std::sort(dirs.begin(), dirs.end(), [](const QFileInfo &a, const QFileInfo &b) { return a.lastModified() < b.lastModified(); });
    const qint64 limit = 12LL * 1024 * 1024 * 1024;
    for (const QFileInfo &d : dirs) {
        if (total <= limit) break;
        const qint64 size = d.isDir() ? dirSize(d.absoluteFilePath()) : d.size();
        if (d.isDir()) QDir(d.absoluteFilePath()).removeRecursively();
        else QFile::remove(d.absoluteFilePath());
        total -= size;
    }
    for (const QFileInfo &f : QDir(m_metadataDir).entryInfoList(QDir::Files))
        if (f.lastModified().msecsTo(now) > 60LL * 24 * 3600'000) QFile::remove(f.absoluteFilePath());
}

QCoro::Task<QJsonObject> TorrentEngine::call(QByteArray verb, QString path, QByteArray body, QByteArray contentType, int timeoutMs)
{
    QNetworkRequest request(QUrl(base() + path));
    request.setTransferTimeout(timeoutMs);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    if (!contentType.isEmpty()) request.setHeader(QNetworkRequest::ContentTypeHeader, contentType);
    std::unique_ptr<QNetworkReply, void (*)(QNetworkReply *)> reply(
        Http::instance().network()->sendCustomRequest(request, verb, body), [](QNetworkReply *r) { r->deleteLater(); });
    co_await reply.get();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray text = reply->readAll();
    if (status < 200 || status >= 300) throw HttpError(status, Strings::get("torrent_engine_error", {QString::fromUtf8(text.left(200))}));
    co_return QJsonDocument::fromJson(text).object();
}

QCoro::Task<TorrentStream> TorrentEngine::open(SavedStream stream)
{
    const TorrentStream opened = co_await add(stream);
    m_streaming.insert(opened.torrentId);
    // Sources warmed up but not chosen stop taking bandwidth from this one.
    const auto others = m_warm;
    m_warm.clear();
    for (const auto &w : others) cancelWarm(w);
    co_return opened;
}

QCoro::Task<TorrentStream> TorrentEngine::openForDownload(SavedStream stream)
{
    const TorrentStream opened = co_await add(stream);
    m_pinned.insert(opened.torrentId);
    co_return opened;
}

QCoro::Task<TorrentStream> TorrentEngine::openForPartialDownload(SavedStream stream)
{
    const TorrentStream opened = co_await openForDownload(stream);
    // rqbit refuses the change while it checks the data already on disk (a torrent added again).
    const qint64 until = QDateTime::currentMSecsSinceEpoch() + 10 * 60'000;
    while (true) {
        try {
            co_await call("POST", "/torrents/" + QString::number(opened.torrentId) + "/update_only_files", "{\"only_files\":[]}", "application/json");
            co_return opened;
        } catch (...) {
            if (QDateTime::currentMSecsSinceEpoch() > until) throw;
        }
        co_await Async::sleep(500);
    }
}

void TorrentEngine::cancelWarm(const std::shared_ptr<Warm> &warm)
{
    warm->cancelled = true;
    const int id = warm->torrentId;
    if (id >= 0 && !m_streaming.contains(id) && !m_pinned.contains(id)) Async::launch([this, id]() { return pause(id); });
}

void TorrentEngine::warmUp(const SavedStream &stream)
{
    const QString hash = stream.infoHash.toLower();
    if (hash.isEmpty() || !available()) return;
    if (std::any_of(m_warm.begin(), m_warm.end(), [&](const auto &w) { return w->hash == hash; })) return;
    auto entry = std::make_shared<Warm>(Warm{hash});
    m_warm.append(entry);
    while (m_warm.size() > kMaxWarm) cancelWarm(m_warm.takeFirst());
    Async::launch([this, entry, stream]() -> QCoro::Task<void> {
        const TorrentStream added = co_await add(stream);
        entry->torrentId = added.torrentId;
        if (entry->cancelled) {
            cancelWarm(entry);
            co_return;
        }
        co_await Async::sleep(kWarmMs);
        if (m_warm.removeOne(entry)) cancelWarm(entry);
    });
}

QCoro::Task<TorrentStream> TorrentEngine::add(SavedStream stream)
{
    if (stream.infoHash.isEmpty()) throw HttpError(0, Strings::get("torrent_no_hash"));
    const QString hash = stream.infoHash.toLower();
    co_await ensureStarted();
    QString magnet = "magnet:?xt=urn:btih:" + hash;
    QStringList trackers = stream.trackers + m_trackers.current();
    trackers.removeDuplicates();
    for (const QString &t : trackers.mid(0, 40)) magnet += "&tr=" + QString::fromLatin1(QUrl::toPercentEncoding(t));
    QString query = "overwrite=true";
    if (stream.fileIdx.isValid()) query += "&only_files=" + QString::number(stream.fileIdx.toInt());

    // A torrent file from an earlier play skips fetching the metadata from peers (~3 s).
    const QString known = m_metadataDir + "/" + hash + ".torrent";
    std::optional<QJsonObject> added;
    if (QFileInfo(known).isFile()) {
        QFile file(known);
        QByteArray bytes;
        if (file.open(QIODevice::ReadOnly)) bytes = file.readAll();
        file.close();
        try {
            added = co_await call("POST", "/torrents?" + query, bytes, "application/x-bittorrent");
            QFile(known).setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
        } catch (...) {
            QFile::remove(known);
        }
    }
    const bool fromFile = added.has_value();
    const qint64 started = QDateTime::currentMSecsSinceEpoch();
    qInfo().noquote() << "torrent: adding" << hash << (fromFile ? "from its saved torrent file" : "from a magnet") << query;
    // From a magnet, rqbit answers once peers sent the metadata (usually 1-3 s). Now and then the
    // first try just hangs while a retry answers at once: wait 30 s, three times, not 90 s once.
    // An abandoned add holds nothing up in rqbit.
    for (int attempt = 1; !added; ++attempt) {
        try {
            added = co_await call("POST", "/torrents?" + query, magnet.toUtf8(), "text/plain", 30'000);
        } catch (const HttpError &e) {
            qWarning().noquote() << "torrent: adding" << hash << "try" << attempt << "failed after" << (QDateTime::currentMSecsSinceEpoch() - started) << "ms:" << e.text;
            if (e.code != 0 || attempt == 3) throw;
        }
    }
    qInfo().noquote() << "torrent: added" << hash << "in" << (QDateTime::currentMSecsSinceEpoch() - started) << "ms";
    if (!(*added)["id"].isDouble()) throw HttpError(0, Strings::get("torrent_not_returned"));
    const int id = (*added)["id"].toInt();
    if (!fromFile) saveMetadata(id, hash);

    struct File { int index; QString name; qint64 length; };
    QList<File> files;
    const QJsonArray list = (*added)["details"].toObject()["files"].toArray();
    for (int i = 0; i < list.size(); ++i) files.append({i, Json::str(list[i].toObject()["name"], ""), list[i].toObject()["length"].toInteger()});
    int fileIdx = 0;
    if (stream.fileIdx.isValid()) fileIdx = stream.fileIdx.toInt();
    else {
        qint64 best = -1;
        for (const File &f : files)
            if (kVideoExt.contains(f.name.section('.', -1).toLower()) && f.length > best) { best = f.length; fileIdx = f.index; }
        if (best < 0)
            for (const File &f : files)
                if (f.length > best) { best = f.length; fileIdx = f.index; }
        // Only download the chosen file.
        try {
            co_await call("POST", "/torrents/" + QString::number(id) + "/update_only_files", QByteArray("{\"only_files\":[") + QByteArray::number(fileIdx) + "]}", "application/json");
        } catch (...) {
        }
    }
    // Re-adding a known torrent returns it as it was (possibly paused by an earlier close()).
    try {
        co_await call("POST", "/torrents/" + QString::number(id) + "/start");
    } catch (...) {
    }
    const QString name = fileIdx < files.size() ? files[fileIdx].name : QString();
    const qint64 length = fileIdx < files.size() ? files[fileIdx].length : 0;
    co_return TorrentStream{base() + "/torrents/" + QString::number(id) + "/stream/" + QString::number(fileIdx), id, name, fileIdx, length};
}

void TorrentEngine::keepMetadata(const QString &infoHash, const QByteArray &bytes)
{
    QDir().mkpath(m_metadataDir);
    QFile file(m_metadataDir + "/" + infoHash.toLower() + ".torrent");
    if (file.open(QIODevice::WriteOnly)) file.write(bytes);
}

void TorrentEngine::saveMetadata(int torrentId, const QString &hash)
{
    const QString url = base() + "/torrents/" + QString::number(torrentId) + "/metadata";
    const QString dir = m_metadataDir;
    Async::launch([url, dir, hash]() -> QCoro::Task<void> {
        QNetworkRequest request{QUrl(url)};
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
        std::unique_ptr<QNetworkReply, void (*)(QNetworkReply *)> reply(Http::instance().network()->get(request), [](QNetworkReply *r) { r->deleteLater(); });
        co_await reply.get();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) co_return;
        Paths::ensure(dir);
        QSaveFile file(dir + "/" + hash + ".torrent");
        if (!file.open(QIODevice::WriteOnly)) co_return;
        file.write(reply->readAll());
        file.commit();
    });
}

QCoro::Task<void> TorrentEngine::pause(int torrentId)
{
    if (m_port <= 0) co_return;
    try {
        co_await call("POST", "/torrents/" + QString::number(torrentId) + "/pause");
    } catch (...) {
    }
}

QCoro::Task<void> TorrentEngine::forget(int torrentId)
{
    m_pinned.remove(torrentId);
    if (m_port <= 0) co_return;
    try {
        co_await call("POST", "/torrents/" + QString::number(torrentId) + "/forget");
    } catch (...) {
    }
}

QCoro::Task<FileProgress> TorrentEngine::fileProgress(int torrentId, int fileIdx)
{
    const QJsonObject details = co_await call("GET", "/torrents/" + QString::number(torrentId));
    const QJsonObject entry = details["files"].toArray().at(fileIdx).toObject();
    const QString folder = Json::str(details["output_folder"]);
    const QStringList components = Json::strings(entry["components"]);
    FileProgress p;
    if (!folder.isEmpty() && !components.isEmpty()) p.file = QDir(folder).filePath(components.join('/'));
    p.total = entry["length"].toInteger();
    const QJsonObject stats = co_await call("GET", "/torrents/" + QString::number(torrentId) + "/stats/v1");
    p.done = std::min(stats["file_progress"].toArray().at(fileIdx).toInteger(), p.total);
    const QJsonObject live = stats["live"].toObject();
    p.downloadBps = qint64(Json::number(live["download_speed"].toObject()["mbps"]) * 1048576);
    p.peers = live["snapshot"].toObject()["peer_stats"].toObject()["live"].toInt();
    co_return p;
}

QCoro::Task<std::optional<TorrentStats>> TorrentEngine::stats(int torrentId)
{
    try {
        const QJsonObject o = co_await call("GET", "/torrents/" + QString::number(torrentId) + "/stats/v1");
        const QJsonObject live = o["live"].toObject();
        TorrentStats s;
        s.downloadBps = qint64(Json::number(live["download_speed"].toObject()["mbps"]) * 1048576);
        s.peers = live["snapshot"].toObject()["peer_stats"].toObject()["live"].toInt();
        const qint64 total = o["total_bytes"].toInteger();
        const qint64 done = o["progress_bytes"].toInteger();
        s.progress = total > 0 ? double(done) / total : 0;
        s.state = Json::str(o["state"], "");
        co_return s;
    } catch (...) {
        co_return std::nullopt;
    }
}

QCoro::Task<QList<QPair<double, double>>> TorrentEngine::haveRanges(int torrentId, int fileIdx)
{
    QList<QPair<double, double>> out;
    try {
        const QString key = QStringLiteral("%1:%2").arg(torrentId).arg(fileIdx);
        if (!m_layouts.contains(key)) {
            const QJsonObject details = co_await call("GET", "/torrents/" + QString::number(torrentId));
            QList<qint64> lengths;
            for (const QJsonValue &f : details["files"].toArray()) lengths.append(f.toObject()["length"].toInteger());
            const PieceLayout layout = PieceLayout::of(lengths, fileIdx, details["total_pieces"].toInteger());
            if (layout.pieceLength <= 0) co_return out;
            m_layouts.insert(key, layout);
        }
        QNetworkRequest request(QUrl(base() + "/torrents/" + QString::number(torrentId) + "/haves"));
        request.setRawHeader("Accept", "application/octet-stream");
        request.setTransferTimeout(10'000);
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
        std::unique_ptr<QNetworkReply, void (*)(QNetworkReply *)> reply(Http::instance().network()->get(request), [](QNetworkReply *r) { r->deleteLater(); });
        co_await reply.get();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) co_return out;
        out = ::haveRanges(reply->readAll(), m_layouts.value(key));
    } catch (...) {
    }
    co_return out;
}

QCoro::Task<void> TorrentEngine::close(int torrentId)
{
    m_streaming.remove(torrentId);
    if (m_port <= 0 || m_pinned.contains(torrentId)) co_return;
    co_await pause(torrentId);
}
