#include "Devices.h"

#include <QJsonDocument>
#include <QTest>

namespace {
constexpr qint64 kNow = 1'800'000'000'000;
constexpr qint64 kDay = 24 * 3600'000LL;

QJsonObject item(const QString &id, const QString &name) { return QJsonObject{{"_id", id}, {"name", name}, {"type", "other"}}; }

QJsonObject card(const QString &id, const QString &name, const QString &platform, qint64 seen, bool accepts = true)
{
    return item("pierr-device:" + id, QStringLiteral(R"({"v":1,"name":"%1","platform":"%2","seen":%3,"accepts":%4})")
        .arg(name, platform).arg(seen).arg(accepts ? "true" : "false"));
}
}

class DevicesTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void othersAreTheRecentDevicesThatTakeDownloads()
    {
        const auto cards = Devices::cards({
            card("me", "Living room PC", "windows", kNow),
            card("phone", "Pixel 8", "android", kNow - kDay),
            card("old-phone", "Pixel 8", "android", kNow - 10 * kDay), // a reinstall's leftover
            card("tablet", "Tablet", "android", kNow - 2 * kDay, false),
            card("gone", "Old PC", "windows", kNow - 90 * kDay),
            item("pierr-device:broken", "not json"),
            item("tt0111161", "The Shawshank Redemption"),
        });
        const auto others = Devices::others(cards, "me", kNow);
        QCOMPARE(others.size(), 1);
        QCOMPARE(others.first().id, QString("phone"));
        QVERIFY(!others.first().computer());
    }

    void pendingFromAndroid()
    {
        // As the Android app writes it (kotlinx: defaults in, nulls out).
        const QString stream = R"({"infoHash":"0123456789abcdef0123456789abcdef01234567","fileIdx":2,"trackers":[],"headers":{}})";
        const QJsonObject fresh = item("pierr-send:me:tv:1399:1:2",
            QStringLiteral(R"({"v":1,"from":"Pixel 8","at":%1,"done":false,"type":"series","tmdbId":1399,"imdbId":"tt0944947","season":1,"episode":2,"title":"Game of Thrones","episodeTitle":"The Kingsroad","poster":"/p.jpg","stream":%2})")
                .arg(kNow - kDay).arg(stream));
        const QJsonObject done = item("pierr-send:me:movie:550", QStringLiteral(R"({"v":1,"from":"P","at":%1,"done":true,"type":"movie","tmdbId":550,"title":"Fight Club","stream":%2})").arg(kNow).arg(stream));
        const QJsonObject stale = item("pierr-send:me:movie:551", QStringLiteral(R"({"v":1,"from":"P","at":%1,"done":false,"type":"movie","tmdbId":551,"title":"Old","stream":%2})").arg(kNow - 8 * kDay).arg(stream));
        const QJsonObject forAnother = item("pierr-send:phone:movie:552", QStringLiteral(R"({"v":1,"from":"PC","at":%1,"done":false,"type":"movie","tmdbId":552,"title":"Other","stream":%2})").arg(kNow).arg(stream));

        const auto pending = Devices::pending({fresh, done, stale, forAnother}, "me", kNow);
        QCOMPARE(pending.size(), 1);
        QCOMPARE(pending.first().first, QString("pierr-send:me:tv:1399:1:2"));
        const Devices::Sent &s = pending.first().second;
        QCOMPARE(s.from, QString("Pixel 8"));
        QCOMPARE(s.type, QString("series"));
        QCOMPARE(s.season.toInt(), 1);
        QCOMPARE(s.episode.toInt(), 2);
        QCOMPARE(s.episodeTitle, QString("The Kingsroad"));
        QCOMPARE(s.stream.fileIdx.toInt(), 2);
    }

    void sendRoundTrip()
    {
        Devices::Sent s;
        s.from = "Living room PC";
        s.at = kNow;
        s.type = "movie";
        s.tmdbId = 550;
        s.title = "Fight Club";
        s.stream.url = "https://example.com/v.mkv";
        const QJsonObject o = Devices::sendItem("pierr-send:phone:movie:550", s, kNow);
        QCOMPARE(o["_id"].toString(), QString("pierr-send:phone:movie:550"));
        QCOMPARE(o["removed"].toBool(), true);
        // Nothing the Android app would read as a value: no season or empty texts.
        const QJsonObject payload = QJsonDocument::fromJson(o["name"].toString().toUtf8()).object();
        QVERIFY(!payload.contains("season"));
        QVERIFY(!payload.contains("imdbId"));
        QCOMPARE(payload["at"].toVariant().toLongLong(), kNow);
        const auto read = Devices::pending({o}, "phone", kNow);
        QCOMPARE(read.size(), 1);
        QCOMPARE(read.first().second.stream.url, s.stream.url);
        QVERIFY(!read.first().second.season.isValid());
    }

    void cardRoundTrip()
    {
        const QJsonObject o = Devices::cardItem("pc", Devices::Card{"Living room PC", "windows", kNow, true}, kNow);
        const auto cards = Devices::cards({o});
        QCOMPARE(cards.value("pc").name, QString("Living room PC"));
        QCOMPARE(cards.value("pc").seen, kNow);
        QVERIFY(cards.value("pc").accepts);
    }

    void sameSource()
    {
        SavedStream a;
        a.infoHash = "ABCDEF";
        a.fileIdx = 1;
        SavedStream b = a;
        b.infoHash = "abcdef";
        b.addonName = "Torrentio";
        QVERIFY(Devices::sameSource(a, b));
        b.fileIdx = 2;
        QVERIFY(!Devices::sameSource(a, b));
        SavedStream link;
        link.url = "https://x/v.mkv";
        QVERIFY(Devices::sameSource(link, link));
        QVERIFY(!Devices::sameSource(link, a));
    }
};

QTEST_GUILESS_MAIN(DevicesTest)
#include "DevicesTest.moc"
