#include "Handoff.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

namespace {
constexpr qint64 kNow = 1'800'000'000'000;
constexpr qint64 kSkew = 5'000;

ProgressEntry entry(const QString &key, qint64 position, qint64 updatedAt, bool elsewhere = true)
{
    ProgressEntry e;
    e.key = key;
    e.positionMs = position;
    e.durationMs = 3'600'000;
    e.updatedAt = updatedAt;
    e.elsewhere = elsewhere;
    return e;
}
}

class HandoffTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void remotePastTheStartWasLeftElsewhere()
    {
        ProgressEntry e = entry("movie:1", 0, 0, false);
        Handoff::takeRemote(e, 600'000, 3'600'000, kNow);
        QVERIFY(e.elsewhere);
        QCOMPARE(e.positionMs, qint64(600'000));
        QCOMPARE(e.updatedAt, kNow);
    }

    void remoteAtTheStartIsNot()
    {
        ProgressEntry e = entry("movie:1", 600'000, 0, true);
        Handoff::takeRemote(e, 0, 3'600'000, kNow);
        QVERIFY(!e.elsewhere);
    }

    void ourOwnPushDoesNotComeBack()
    {
        // Pushes send the entry's updatedAt as lastWatched: the next pull sees the same time.
        const ProgressEntry ours = entry("movie:1", 600'000, kNow, false);
        QVERIFY(!Handoff::remoteIsNewer(ours, kNow, kSkew));
        QVERIFY(!Handoff::remoteIsNewer(ours, kNow + kSkew, kSkew));
        QVERIFY(Handoff::remoteIsNewer(ours, kNow + kSkew + 1, kSkew));
        QVERIFY(Handoff::remoteIsNewer(std::nullopt, kNow, kSkew));
    }

    void picksTheNewestOfTheLastDay()
    {
        const QList<ProgressEntry> entries{
            entry("movie:1", 600'000, kNow - 3'600'000),
            entry("movie:2", 600'000, kNow - 60'000),
            entry("movie:3", 600'000, kNow - Handoff::WindowMs - 1),
        };
        const auto picked = Handoff::pick(entries, kNow);
        QVERIFY(picked);
        QCOMPARE(picked->key, QString("movie:2"));
    }

    void skipsWhatIsNotAHandoff()
    {
        const QList<ProgressEntry> entries{
            entry("played-here", 600'000, kNow, false),
            entry("at-the-start", 0, kNow),
            entry("finished", 3'500'000, kNow),
            entry("too-old", 600'000, kNow - Handoff::WindowMs),
        };
        QVERIFY(!Handoff::pick(entries, kNow));
    }

    void datastoreMetaNewestChange()
    {
        // Rows of [id, mtime]: a number of milliseconds or an ISO date, whichever is newer wins.
        const QJsonValue result = QJsonDocument::fromJson(R"([
            ["tt0111161", 1700000000000],
            ["tt0944947", "2026-12-03T10:00:00.000Z"],
            ["tt0068646", "not a date"],
            ["broken"]
        ])").array();
        QCOMPARE(Handoff::newestChange(result), std::optional<qint64>(1'796'292'000'000));
        QJsonArray one;
        one.append(QJsonArray{"tt1", 5.0});
        QCOMPARE(Handoff::newestChange(one), std::optional<qint64>(5));
        QVERIFY(!Handoff::newestChange(QJsonArray{}));
        QVERIFY(!Handoff::newestChange(QJsonValue()));
    }

    void clock()
    {
        QCOMPARE(Handoff::clock(2'530'000), QString("42:10"));
        QCOMPARE(Handoff::clock(65'000), QString("1:05"));
        QCOMPARE(Handoff::clock(3'723'000), QString("1:02:03"));
    }
};

QTEST_GUILESS_MAIN(HandoffTest)
#include "HandoffTest.moc"
