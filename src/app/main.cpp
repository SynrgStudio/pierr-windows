#include "App.h"
#include "Async.h"
#include "CastManager.h"
#include "Bench.h"
#include "Downloads.h"
#include "EpisodeCalendar.h"
#include "Json.h"
#include "Progress.h"
#include "Settings.h"
#include "WatchLog.h"
#include "Watchlist.h"
#include "ComicImages.h"
#include "IconProvider.h"
#include "ExtensionStores.h"
#include "Opds.h"
#include "Remote.h"
#include "Suwayomi.h"
#include "SuwayomiEngine.h"

#include <QElapsedTimer>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include "JsonStore.h"
#include "Native.h"
#include "Paths.h"
#include "Registry.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QCryptographicHash>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlNetworkAccessManagerFactory>
#include <QQuickWindow>
#include <QThread>
#include <QTimer>

#include <clocale>
#include <cstdio>

namespace {
/** Posters and backdrops are kept on disk between launches. */
class CachedNetwork : public QQmlNetworkAccessManagerFactory
{
public:
    QNetworkAccessManager *create(QObject *parent) override
    {
        auto manager = new QNetworkAccessManager(parent);
        auto cache = new QNetworkDiskCache(manager);
        // One folder per thread that loads: the GUI thread and the image loader.
        const bool gui = QThread::currentThread() == qApp->thread();
        cache->setCacheDirectory(Paths::cache() + (gui ? "/images-main" : "/images"));
        cache->setMaximumCacheSize(400LL * 1024 * 1024);
        manager->setCache(cache);
        return manager;
    }
};

/** Qt's warnings (QML errors included) go to pierr.log in the data folder: the app has no console. */
void logToFile(QtMsgType type, const QMessageLogContext &, const QString &message)
{
    static QFile *file = [] {
        // The last run's log is kept beside it: what went wrong is usually in the run before this one.
        const QString path = Paths::data() + "/pierr.log", previous = Paths::data() + "/pierr.previous.log";
        QFile::remove(previous);
        QFile::rename(path, previous);
        auto f = new QFile(path);
        // Without a log file the app still runs: write() then just fails.
        (void)f->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);
        return f;
    }();
    static const char *levels[] = {"debug", "warning", "critical", "fatal", "info"};
    file->write(QString("%1 %2 %3\n").arg(Native::msSinceProcessStart(), 6, 'f', 0).arg(QLatin1String(levels[type]), message).toUtf8());
    file->flush();
}
}

/**
 * `--check-data <dir>`: reads each data file in [dir] the way the app does and writes it back as
 * <name>.roundtrip.json beside it, to compare with the original (nothing may get lost moving from
 * the Compose version). No window.
 */
static int checkData(const QString &dir)
{
    Registry::registerTypes();
    auto roundtrip = [&](const QString &name, auto parse) {
        QFile in(dir + "/" + name);
        if (!in.open(QIODevice::ReadOnly)) return;
        const QJsonDocument doc = QJsonDocument::fromJson(in.readAll());
        QFile out(dir + "/" + QString(name).replace(".json", ".roundtrip.json"));
        if (out.open(QIODevice::WriteOnly)) out.write(QJsonDocument(parse(doc.object())).toJson(QJsonDocument::Indented));
    };
    roundtrip("settings.json", [](const QJsonObject &o) { return Json::toObject(Json::fromObject<Settings>(o)); });
    roundtrip("progress.json", [](const QJsonObject &o) { return Json::toObject(Json::fromObject<ProgressData>(o)); });
    roundtrip("watchlist.json", [](const QJsonObject &o) { return Json::toObject(Json::fromObject<WatchlistData>(o)); });
    roundtrip("watchlog.json", [](const QJsonObject &o) { return Json::toObject(Json::fromObject<WatchLog>(o)); });
    roundtrip("episodes.json", [](const QJsonObject &o) { return Json::toObject(Json::fromObject<CalendarData>(o)); });
    roundtrip("downloads.json", [](const QJsonObject &o) { return Json::toObject(Json::fromObject<DownloadData>(o)); });
    return 0;
}

/**
 * `--check-cast <video> [description url | cast://host:port]`: finds TVs (or uses the one given),
 * sends [video] to the first one for a few seconds (from 0:30, pausing and seeking once), prints
 * what the TV reports, and stops. With scripts/fake-tv.py or fake-chromecast.py it checks casting
 * with no TV around. No window.
 */
/**
 * `--check-suwayomi [series folder] [stores]`: installs the Suwayomi on this computer if it isn't (the
 * download is big), starts it, copies [series folder] into its Local source, and walks what Pierr
 * uses: the extension stores and extensions (GraphQL), the OPDS root, the Local source, a series,
 * a chapter's entry and its first page; [stores] (links, as pasted) are added, counted and taken
 * out again, with nothing installed. Prints each step. No window; with PIERR_DATA set it uses
 * that data folder's copy of Suwayomi.
 */
static int checkSuwayomi(const QString &series, const QString &storesText)
{
    Registry::registerTypes();
    SuwayomiEngine *engine = App::instance().suwayomi();
    int code = 1;
    auto print = [](const QString &text) {
        std::printf("%s\n", text.toUtf8().constData());
        std::fflush(stdout);
    };
    Async::launch([&]() -> QCoro::Task<void> {
        if (!engine->installed()) {
            print(QStringLiteral("installing (%1 MB)").arg(engine->downloadMb()));
            engine->install();
            int last = -1;
            while (engine->state() == QLatin1String("downloading") || engine->state() == QLatin1String("absent")) {
                const int step = int(engine->progress() * 10);
                if (step != last) print(QStringLiteral("  %1%").arg(step * 10));
                last = step;
                co_await Async::sleep(500);
            }
            if (engine->state() == QLatin1String("failed")) {
                print("install failed: " + engine->message());
                qApp->exit(1);
                co_return;
            }
        }
        if (!series.isEmpty()) {
            const QString target = SuwayomiEngine::localSourceDir() + "/" + QFileInfo(series).fileName();
            QDir().mkpath(target);
            for (const QFileInfo &f : QDir(series).entryInfoList(QDir::Files))
                if (!QFile::exists(target + "/" + f.fileName())) QFile::copy(f.filePath(), target + "/" + f.fileName());
        }
        QElapsedTimer timer;
        timer.start();
        const bool up = co_await engine->ready();
        print(QStringLiteral("start: %1 in %2 s (%3)").arg(up ? "running" : "failed").arg(timer.elapsed() / 1000.0, 0, 'f', 1).arg(up ? App::instance().reading()->server("local")->url : engine->message()));
        if (!up) {
            qApp->exit(1);
            co_return;
        }
        try {
            const QJsonObject data = co_await Suwayomi::graphql("local", "mutation { fetchExtensions(input: {}) { extensions { pkgName } extensionStores { indexUrl } } }");
            const QJsonObject fetched = data.value("fetchExtensions").toObject();
            print(QStringLiteral("graphql: %1 stores, %2 extensions").arg(fetched.value("extensionStores").toArray().size()).arg(fetched.value("extensions").toArray().size()));
            // Stores to try: added, counted (nothing installed), and taken out again.
            const QStringList stores = ExtensionStores::indexUrls(storesText);
            for (const QString &url : stores) {
                try {
                    const QJsonObject added = co_await Suwayomi::graphql("local", "mutation($url: String!) { addExtensionStore(input: {indexUrl: $url}) { extensionStore { name indexUrl } } }", QJsonObject{{"url", url}});
                    const QJsonObject store = added.value("addExtensionStore").toObject().value("extensionStore").toObject();
                    print("store " + url + ": " + store.value("name").toString() + " (kept as " + store.value("indexUrl").toString() + ")");
                } catch (const HttpError &e) {
                    print("store " + url + ": failed, " + e.text);
                }
            }
            if (!stores.isEmpty()) {
                const QJsonObject all = (co_await Suwayomi::graphql("local", "mutation { fetchExtensions(input: {}) { extensions { pkgName isInstalled } extensionStores { indexUrl } } }")).value("fetchExtensions").toObject();
                print(QStringLiteral("with them: %1 stores, %2 extensions offered").arg(all.value("extensionStores").toArray().size()).arg(all.value("extensions").toArray().size()));
                // Every store goes, by the address the server kept (that's what it matches on).
                for (const QJsonValue &v : all.value("extensionStores").toArray())
                    co_await Suwayomi::graphql("local", "mutation($url: String!) { removeExtensionStore(input: {indexUrl: $url}) { clientMutationId } }", QJsonObject{{"url", v.toObject().value("indexUrl").toString()}});
                const QJsonObject after = (co_await Suwayomi::graphql("local", "query { extensionStores { nodes { indexUrl } } }"));
                print(QStringLiteral("stores taken out again: %1 left").arg(after.value("extensionStores").toObject().value("nodes").toArray().size()));
            }
            const QString base = App::instance().reading()->server("local")->url + "/api/opds/v1.2";
            auto feed = [&](const QString &url) -> QCoro::Task<Opds::Feed> {
                co_return Opds::parse(co_await Remote::get(QUrl(url), {}), QUrl(url));
            };
            const Opds::Feed rootFeed = co_await feed(base);
            print(QStringLiteral("opds root: %1 entries").arg(rootFeed.entries.size()));
            Opds::Feed local = co_await feed(base + "/explore/source/0");
            print(QStringLiteral("local source: %1 series").arg(local.entries.size()));
            const Opds::Feed found = co_await Suwayomi::searchSource("local", "0", "Demo", 1);
            print(QStringLiteral("search \"Demo\" in it: %1 series%2").arg(found.entries.size()).arg(found.entries.isEmpty() ? QString() : ", first leads to " + found.entries[0].navigation.path()));
            if (!local.entries.isEmpty()) {
                const Opds::Feed chapters = co_await feed(local.entries[0].navigation.toString());
                print(QStringLiteral("series \"%1\": %2 chapters").arg(local.entries[0].title).arg(chapters.entries.size()));
                if (!chapters.entries.isEmpty()) {
                    const Opds::Entry &c = chapters.entries.last();
                    print(QStringLiteral("chapter \"%1\": stream=%2 detail=%3").arg(c.title, c.stream.isEmpty() ? "no" : "yes", c.detail.isEmpty() ? "no" : "yes"));
                    Opds::Entry readable = c;
                    if (readable.stream.isEmpty() && !c.detail.isEmpty()) {
                        const Opds::Feed d = co_await feed(c.detail.toString());
                        for (const Opds::Entry &e : d.entries)
                            if (!e.stream.isEmpty()) { readable = e; break; }
                    }
                    if (!readable.stream.isEmpty()) {
                        const QByteArray page = co_await Remote::get(Opds::pageUrl(readable.stream, 0), {});
                        const QImage image = QImage::fromData(page);
                        print(QStringLiteral("page 1 of %1: %2 bytes, %3x%4").arg(readable.pages).arg(page.size()).arg(image.width()).arg(image.height()));
                        code = image.isNull() ? 1 : 0;
                    } else {
                        print("no page stream");
                    }
                }
            }
        } catch (const HttpError &e) {
            print("error: " + e.text);
        }
        qApp->exit(code);
    });
    return QCoreApplication::exec() == 0 ? code : 1;
}

static int checkCast(const QString &video, const QString &location)
{
    CastManager cast;
    int code = 1;
    Async::launch([&]() -> QCoro::Task<void> {
        auto print = [&](const char *what) {
            const auto &s = cast.state();
            std::printf("%s: %s\n", what, !s ? "no state" : QStringLiteral("%1 connecting=%2 playing=%3 failed=%4 at %5/%6 ms").arg(s->device.name).arg(s->connecting).arg(s->playing).arg(s->failed).arg(s->positionMs).arg(s->durationMs).toUtf8().constData());
            std::fflush(stdout);
        };
        std::optional<DlnaDevice> found;
        if (location.startsWith(QLatin1String("cast://"))) {
            // A Chromecast at host:port (scripts/fake-chromecast.py).
            const QUrl url(location);
            DlnaDevice device;
            device.cast = true;
            device.host = url.host();
            device.port = quint16(url.port(8009));
            device.udn = "cast:" + url.host();
            device.name = "Chromecast at " + url.host();
            found = device;
        } else if (!location.isEmpty()) {
            found = co_await Async::orDefault(Dlna::describe(location));
        } else {
            cast.discover();
            for (int i = 0; i < 50 && cast.devices().isEmpty(); ++i) co_await Async::sleep(100);
            if (!cast.devices().isEmpty()) found = cast.devices().first();
        }
        if (!found) {
            std::printf("no TVs found\n");
        } else {
            const DlnaDevice device = *found;
            std::printf("found %s (%s)\n", device.name.toUtf8().constData(), device.avTransport.toUtf8().constData());
            CastMedia media;
            media.mime = CastManager::mimeFor(video);
            if (video.startsWith(QLatin1String("http")))
                media.source = {LanServer::Item::Kind::Upstream, video, {}, {}, {}, media.mime};
            else
                media.source = {LanServer::Item::Kind::LocalFile, {}, {}, video, {}, media.mime};
            media.title = QFileInfo(video).completeBaseName();
            media.startMs = 30'000;
            media.subtitles = QList<SubtitleCue>{{1'000, 3'000, "Hello"}, {4'000, 6'000, "World"}};
            const bool ok = co_await cast.start(device, media);
            std::printf("start: %s\n", ok ? "ok" : "failed");
            co_await Async::sleep(2'500);
            print("playing");
            cast.togglePause();
            co_await Async::sleep(1'500);
            print("paused");
            cast.seek(60'000);
            cast.togglePause();
            co_await Async::sleep(2'500);
            print("after seek");
            std::printf("stopped at %lld ms\n", cast.stop());
            code = ok ? 0 : 1;
        }
        co_await Async::sleep(500);
        QCoreApplication::exit(code);
    });
    return QCoreApplication::exec();
}

int main(int argc, char *argv[])
{
    if (argc >= 3 && QByteArray(argv[1]) == "--check-data") {
        QCoreApplication core(argc, argv);
        return checkData(QString::fromLocal8Bit(argv[2]));
    }
    if (argc >= 2 && QByteArray(argv[1]) == "--check-suwayomi") {
        QCoreApplication core(argc, argv);
        return checkSuwayomi(argc >= 3 ? QString::fromLocal8Bit(argv[2]) : QString(), argc >= 4 ? QString::fromLocal8Bit(argv[3]) : QString());
    }
    if (argc >= 3 && QByteArray(argv[1]) == "--check-cast") {
        QCoreApplication core(argc, argv);
        return checkCast(QString::fromLocal8Bit(argv[2]), argc >= 4 ? QString::fromLocal8Bit(argv[3]) : QString());
    }
    Native::warmUpGpu();
    Native::setAppId();
    for (int i = 1; i < argc; ++i) {
        // Measuring and the tour play videos: they keep that out of the user's progress and lists.
        if (QByteArray(argv[i]) == "--bench" || QByteArray(argv[i]) == "--tour") qputenv("PIERR_DATA", QByteArray("Pierr-") + (argv[i] + 2));
        // And out of the speakers: they run unattended on a hidden desktop, whose sound still plays.
        if (QByteArray(argv[i]) == "--tour") qputenv("PIERR_SILENT", "1");
    }
    qInstallMessageHandler(logToFile);
    // mpv draws through OpenGL into the scene.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QGuiApplication app(argc, argv);
    app.setApplicationName("Pierr");
    app.setOrganizationName("");
    app.setWindowIcon(QIcon(":/qt/qml/Pierr/resources/icon.png"));
    // libmpv needs C number formatting.
    std::setlocale(LC_NUMERIC, "C");

    // One Pierr per data folder: a second one hands its files or links over, brings the first one
    // to the front, and quits.
    const QString instance = "Pierr-" + QString::fromLatin1(QCryptographicHash::hash(Paths::data().toUtf8(), QCryptographicHash::Md5).toHex().left(12));
    QStringList handOver;
    for (const QString &a : app.arguments().mid(1))
        if (!a.startsWith(QLatin1String("--"))) handOver.append(a);
    {
        QLocalSocket other;
        other.connectToServer(instance);
        if (other.waitForConnected(500)) {
            other.write((handOver.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
            other.waitForBytesWritten(1000);
            other.disconnectFromServer();
            return 0;
        }
    }
    QLocalServer instanceServer;
    QLocalServer::removeServer(instance);
    instanceServer.listen(instance);

    // The first time this version opens the Compose app's data, a copy of it is kept aside.
    if (QDir(Paths::data()).exists("settings.json") && !QDir(Paths::data()).exists("before-0.2")) {
        QDir(Paths::data()).mkdir("before-0.2");
        for (const QString &name : QDir(Paths::data()).entryList({"*.json"}, QDir::Files))
            QFile::copy(Paths::data() + "/" + name, Paths::data() + "/before-0.2/" + name);
    }
    Registry::registerTypes();
    App &core = App::instance();
    core.setBench(app.arguments().contains("--bench"));
    Bench::instance()->mark("app_created");

    const int font = QFontDatabase::addApplicationFont(":/qt/qml/Pierr/fonts/inter.ttf");
    if (font >= 0) {
        QFont inter(QFontDatabase::applicationFontFamilies(font).value(0));
        inter.setHintingPreference(QFont::PreferNoHinting);
        app.setFont(inter);
    }

    CachedNetwork network;
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&network);
    engine.addImageProvider("icon", new IconProvider);
    engine.addImageProvider("comiccover", new ComicCoverProvider);
    engine.addImageProvider("comicpage", new ComicPageProvider);
    engine.addImageProvider("comicremote", new ComicRemoteProvider);
    engine.rootContext()->setContextProperty("benchMode", core.bench());
    engine.rootContext()->setContextProperty("tourMode", app.arguments().contains("--tour"));
    engine.rootContext()->setContextProperty("bench", Bench::instance());
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Pierr", "Main");
    if (engine.rootObjects().isEmpty()) return 1;

    auto window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    Native::styleWindow(window);
    Bench::instance()->watch(window);
    Bench::instance()->mark("window_created");
    QObject::connect(window, &QQuickWindow::frameSwapped, window, [] { Bench::instance()->mark("first_frame"); }, Qt::SingleShotConnection);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [] { App::instance().writeAll(); });
    QObject::connect(&instanceServer, &QLocalServer::newConnection, &app, [&instanceServer] {
        while (QLocalSocket *socket = instanceServer.nextPendingConnection()) {
            QObject::connect(socket, &QLocalSocket::disconnected, socket, [socket] {
                const QStringList lines = QString::fromUtf8(socket->readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                Q_EMIT App::instance().openRequested(lines);
                socket->deleteLater();
            });
        }
    });
    // --tray (starting with Windows): only the notification area until the user opens it.
    if (!app.arguments().contains("--tray")) window->show();
    // Files or links Pierr was opened with.
    if (!handOver.isEmpty()) QTimer::singleShot(0, [handOver] { Q_EMIT App::instance().openRequested(handOver); });
    // Not for --bench/--tour: they measure the app alone.
    if (!core.bench() && !app.arguments().contains("--tour")) QTimer::singleShot(0, [] { App::instance().startBackgroundWork(); });
    return app.exec();
}
