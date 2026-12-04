#include "StreamFallback.h"

#include <QTest>

namespace {
StreamOption torrent(const QString &hash, int qualityRank, int seeders, QStringList tags = {})
{
    StreamOption o;
    o.key = hash;
    o.addonName = QStringLiteral("Addon");
    o.title = hash;
    o.qualityRank = qualityRank;
    o.tags = tags;
    o.seeders = seeders;
    o.kind = Stream::Kind::Torrent;
    o.saved.infoHash = hash;
    o.saved.fileIdx = 0;
    o.saved.addonName = o.addonName;
    return o;
}

StreamOption link(const QString &url, int qualityRank)
{
    StreamOption o;
    o.key = url;
    o.addonName = QStringLiteral("Addon");
    o.title = url;
    o.qualityRank = qualityRank;
    o.cached = true;
    o.kind = Stream::Kind::Direct;
    o.saved.url = url;
    o.saved.addonName = o.addonName;
    return o;
}

QString keyOf(const std::optional<StreamOption> &o) { return o ? o->key : QString(); }

constexpr int HD = 2, FHD = 3, UHD = 4;
}

class StreamFallbackTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void liveSeedsReplaceTheAddonsWhereATrackerAnswered()
    {
        const QList<StreamOption> options{torrent("a", FHD, 20), torrent("b", FHD, 5), link("http://x", FHD)};
        const QList<StreamOption> live = StreamFallback::withLiveSeeds(options, {{"a", {0, 0}}});
        QList<int> seeds;
        for (const StreamOption &o : live) seeds.append(o.seeders);
        // -1: the link has no seed count.
        QCOMPARE(seeds, QList<int>({0, 5, -1}));
    }

    void skipsWhatWasTriedDeadTorrentsAndCams()
    {
        const StreamOption current = torrent("a", FHD, 0);
        const QList<StreamOption> options{
            current,
            torrent("b", FHD, 0),
            torrent("c", FHD, 80, {"CAM"}),
            torrent("d", FHD, 40),
            torrent("e", FHD, 60),
        };
        QCOMPARE(keyOf(StreamFallback::next(options, current.saved, {}, true)), QStringLiteral("e"));
        QCOMPARE(keyOf(StreamFallback::next(options, current.saved, {"e"}, true)), QStringLiteral("d"));
        QVERIFY(!StreamFallback::next(options, current.saved, {"d", "e"}, true));
    }

    void healthyFirstThenTheSameQuality()
    {
        const StreamOption current = torrent("a", FHD, 0);
        const QList<StreamOption> options{
            current,
            torrent("uhd-few", UHD, 2),
            torrent("hd", HD, 300),
            torrent("fhd", FHD, 9),
            torrent("uhd", UHD, 50),
        };
        QCOMPARE(keyOf(StreamFallback::next(options, current.saved, {}, true)), QStringLiteral("fhd"));
        QCOMPARE(keyOf(StreamFallback::next(options, current.saved, {"fhd"}, true)), QStringLiteral("uhd"));
    }

    void withoutTheEngineOnlyLinks()
    {
        const StreamOption current = torrent("a", FHD, 0);
        const QList<StreamOption> options{current, torrent("b", FHD, 50), link("http://x", HD)};
        QCOMPARE(keyOf(StreamFallback::next(options, current.saved, {}, false)), QStringLiteral("http://x"));
    }

    void unknownSeedsStillCount()
    {
        // An addon that gives no count (-1) and no tracker answer: not dead, but not healthy either.
        const StreamOption current = torrent("a", FHD, 0);
        const QList<StreamOption> options{current, torrent("unknown", FHD, -1), torrent("few", HD, 6)};
        QCOMPARE(keyOf(StreamFallback::next(options, current.saved, {}, true)), QStringLiteral("few"));
        QCOMPARE(keyOf(StreamFallback::next(options, current.saved, {"few"}, true)), QStringLiteral("unknown"));
    }
};

QTEST_GUILESS_MAIN(StreamFallbackTest)
#include "StreamFallbackTest.moc"
