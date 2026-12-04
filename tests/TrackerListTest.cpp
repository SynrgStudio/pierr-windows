#include "TrackerList.h"

#include <QCoro/QCoroTask>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include <stdexcept>

namespace {
const QStringList kBuiltIn = {QStringLiteral("udp://built.in:1/announce")};
const QByteArray kFetched = "udp://a.example:1337/announce\n\nhttp://b.example:80/announce\n";
const QStringList kExpected = {QStringLiteral("udp://a.example:1337/announce"), QStringLiteral("http://b.example:80/announce")};

TrackerList::Fetch answer(QByteArray body, int *fetches = nullptr)
{
    return [body, fetches](QUrl) -> QCoro::Task<QByteArray> {
        if (fetches) ++*fetches;
        co_return body;
    };
}
} // namespace

class TrackerListTest : public QObject
{
    Q_OBJECT

private slots:
    void parseKeepsTrackersOnly()
    {
        const QString text = QStringLiteral(
            "# comment\nudp://a.example:1337/announce\n\nhttps://c.example/announce\nudp://a.example:1337/announce\n"
            "magnet:?xt=urn:btih:abc\njavascript:alert(1)\nudp://:80/announce\nnot a url\n");
        QCOMPARE(TrackerList::parse(text), QStringList({QStringLiteral("udp://a.example:1337/announce"), QStringLiteral("https://c.example/announce")}));
        QStringList many;
        for (int i = 1; i <= 50; ++i) many << QStringLiteral("udp://t%1.example:1/announce").arg(i);
        QCOMPARE(TrackerList::parse(many.join('\n')).size(), TrackerList::Max);
    }

    void builtInUntilFetchedThenTheFetchedOneIsKept()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath("trackers.txt");
        TrackerList list(file, kBuiltIn, answer(kFetched), {QStringLiteral("https://x")});
        QCOMPARE(list.current(), kBuiltIn);
        QCoro::waitFor(list.refresh());
        QCOMPARE(list.current(), kExpected);
        // A new start reads it from the file, without fetching.
        TrackerList again(file, kBuiltIn, [](QUrl) -> QCoro::Task<QByteArray> { throw std::runtime_error("offline"); co_return {}; });
        QCOMPARE(again.current(), kExpected);
    }

    void aFailedOrEmptyFetchKeepsWhatThereWas()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath("trackers.txt");
        qint64 now = 0;
        TrackerList first(file, kBuiltIn, answer(kFetched), {QStringLiteral("https://x")}, 3LL * 24 * 3'600'000, [&] { return now; });
        QCoro::waitFor(first.refresh());
        now = QFileInfo(file).lastModified().toMSecsSinceEpoch() + 10LL * 24 * 3'600'000;
        QStringList asked;
        TrackerList list(
            file, kBuiltIn,
            [&asked](QUrl url) -> QCoro::Task<QByteArray> {
                asked << url.toString();
                if (url.host() == QLatin1String("down")) throw std::runtime_error("down");
                co_return QByteArray("<html>oops</html>");
            },
            {QStringLiteral("https://down"), QStringLiteral("https://empty")}, 3LL * 24 * 3'600'000, [&] { return now; });
        QCoro::waitFor(list.refresh());
        QCOMPARE(asked, QStringList({QStringLiteral("https://down"), QStringLiteral("https://empty")}));
        QCOMPARE(list.current(), kExpected);
    }

    void aFreshListIsNotFetchedAgain()
    {
        QTemporaryDir dir;
        int fetches = 0;
        TrackerList list(dir.filePath("trackers.txt"), kBuiltIn, answer(kFetched, &fetches), {QStringLiteral("https://x")});
        QCoro::waitFor(list.refresh());
        QCoro::waitFor(list.refresh());
        QCOMPARE(fetches, 1);
    }
};

QTEST_GUILESS_MAIN(TrackerListTest)
#include "TrackerListTest.moc"
