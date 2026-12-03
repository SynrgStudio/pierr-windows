#include "WatchedBitfield.h"

#include <QtTest>

/** Vectors from stremio-core's own tests (stremio-watched-bitfield), as in the Kotlin app's test. */
class WatchedBitfieldTest : public QObject
{
    Q_OBJECT

    static QStringList episodes(const QString &prefix, int from, int to)
    {
        QStringList ids;
        for (int i = from; i <= to; ++i) ids << prefix + QString::number(i);
        return ids;
    }

private Q_SLOTS:
    void readsStremioValue()
    {
        const QStringList nine = episodes("tt2934286:1:", 1, 9);
        const auto wb = WatchedBitfield::parse("tt2934286:1:5:5:eJyTZwAAAEAAIA==", nine);
        QVERIFY(wb.get("tt2934286:1:5"));
        QVERIFY(!wb.get("tt2934286:1:6"));
        // Writing it back gives a value Stremio reads the same way.
        const auto again = WatchedBitfield::parse(wb.serialize(), nine);
        QCOMPARE(again.watched(), wb.watched());
        QVERIFY(wb.serialize().startsWith("tt2934286:1:5:5:"));
    }

    void emptyMatchesStremio() { QCOMPARE(WatchedBitfield::empty({}).serialize(), QString("undefined:1:eJwDAAAAAAE=")); }

    void roundTripsManyVideos()
    {
        const QStringList ids = episodes("tt2934286:1:", 1, 499);
        auto wb = WatchedBitfield::empty(ids);
        for (int i = 0; i < ids.size(); ++i) wb.set(ids[i], i % 2 == 0);
        const auto back = WatchedBitfield::parse(wb.serialize(), ids);
        for (int i = 0; i < ids.size(); ++i) QCOMPARE(back.get(ids[i]), i % 2 == 0);
    }

    void linesUpWhenEpisodesAreAddedBefore()
    {
        // Watched 1x1..1x3 when the list started at 1x1; now two specials come first.
        const QStringList before = episodes("tt1:1:", 1, 5);
        auto wb = WatchedBitfield::empty(before);
        for (int i = 1; i <= 3; ++i) wb.set("tt1:1:" + QString::number(i), true);
        const auto moved = WatchedBitfield::parse(wb.serialize(), QStringList{"tt1:0:1", "tt1:0:2"} + before);
        QCOMPARE(moved.watched(), (QSet<QString>{"tt1:1:1", "tt1:1:2", "tt1:1:3"}));
    }

    void unknownAnchorMeansNothingWatched()
    {
        const auto wb = WatchedBitfield::parse("tt9:1:1:1:eJyTZwAAAEAAIA==", episodes("tt2934286:1:", 1, 9));
        QVERIFY(wb.watched().isEmpty());
    }
};

QTEST_GUILESS_MAIN(WatchedBitfieldTest)
#include "WatchedBitfieldTest.moc"
