#include "Dropped.h"

#include <QCryptographicHash>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class DroppedTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void magnetWithHexHash()
    {
        const SavedStream s = Dropped::magnet("magnet:?xt=urn:btih:08ADA5A7A6183AAE1E09D831DF6748D566095A10&dn=Sintel&tr=udp%3A%2F%2Ftracker.example%3A80");
        QCOMPARE(s.infoHash, QString("08ada5a7a6183aae1e09d831df6748d566095a10"));
        QCOMPARE(s.filename, QString("Sintel"));
        QCOMPARE(s.trackers, QStringList{"udp://tracker.example:80"});
    }

    void magnetWithBase32Hash()
    {
        // The same hash in base32.
        const SavedStream s = Dropped::magnet("magnet:?xt=urn:btih:BCW2LJ5GDA5K4HQJ3AY56Z2I2VTASWQQ");
        QCOMPARE(s.infoHash, QString("08ada5a7a6183aae1e09d831df6748d566095a10"));
    }

    void notAMagnet() { QVERIFY(Dropped::magnet("https://example.com").infoHash.isEmpty()); }

    void torrentFileHashIsTheInfoDictionary()
    {
        const QByteArray info = "d6:lengthi1024e4:name9:movie.mkv12:piece lengthi16384e6:pieces20:aaaaaaaaaaaaaaaaaaaae";
        const QByteArray bytes = "d8:announce18:udp://a.example:8013:announce-listll18:udp://a.example:80el17:udp://b.example:1ee4:info" + info + "e";
        const Dropped::TorrentFile t = Dropped::parseTorrent(bytes);
        QCOMPARE(t.infoHash, QString::fromLatin1(QCryptographicHash::hash(info, QCryptographicHash::Sha1).toHex()));
        QCOMPARE(t.name, QString("movie.mkv"));
        QCOMPARE(t.trackers, (QStringList{"udp://a.example:80", "udp://b.example:1"}));
    }

    void brokenTorrent() { QVERIFY(Dropped::parseTorrent("d4:infod4:name").infoHash.isEmpty()); }

    void filesByExtension()
    {
        QTemporaryDir dir;
        auto make = [&](const QString &name) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
        };
        make("Movie.MKV");
        make("Movie.es.srt");
        make("Book 1.cbz");
        make("notes.txt");
        QCOMPARE(Dropped::classify(QUrl::fromLocalFile(dir.filePath("Movie.MKV")).toString()).kind, Dropped::Kind::Video);
        QCOMPARE(Dropped::classify(dir.filePath("Movie.es.srt")).kind, Dropped::Kind::Subtitle);
        QCOMPARE(Dropped::classify(dir.filePath("Book 1.cbz")).kind, Dropped::Kind::Comic);
        QCOMPARE(Dropped::classify(dir.filePath("Book 1.cbz")).title, QString("Book 1"));
        QCOMPARE(Dropped::classify(dir.filePath("notes.txt")).kind, Dropped::Kind::None);
        QCOMPARE(Dropped::classify(dir.filePath("missing.mkv")).kind, Dropped::Kind::None);
        QCOMPARE(Dropped::classify("magnet:?xt=urn:btih:08ada5a7a6183aae1e09d831df6748d566095a10").kind, Dropped::Kind::Torrent);
    }
};

QTEST_GUILESS_MAIN(DroppedTest)
#include "DroppedTest.moc"
