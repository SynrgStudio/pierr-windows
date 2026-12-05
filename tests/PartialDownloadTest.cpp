#include "PartialDownload.h"

#include <QTest>

using PartialDownload::ByteSpan;

namespace {
constexpr qint64 kMb = 1024 * 1024;

ProgressEntry entry(qint64 positionMin, qint64 durationMin = 120)
{
    ProgressEntry e;
    e.key = "movie:1";
    e.positionMs = positionMin * 60'000;
    e.durationMs = durationMin * 60'000;
    return e;
}
}

/** Same cases as the Android app's PartialDownloadTest. */
class PartialDownloadTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void savesTheBeginningAndFromTheStartToTheEnd()
    {
        const qint64 size = 4'000 * kMb;
        const qint64 start = qint64(double(size) * 0.43);
        // 1% of the file beats the 32 MB minimum here.
        QCOMPARE(PartialDownload::ranges(size, 0.43), (QList<ByteSpan>{{0, size / 100}, {start, size}}));
    }

    void aSmallFileStillGetsTheMinimumBeginning() { QCOMPARE(PartialDownload::ranges(500 * kMb, 0.5).first(), (ByteSpan{0, 32 * kMb})); }

    void theBeginningNeverRunsIntoTheRest()
    {
        QCOMPARE(PartialDownload::ranges(100 * kMb, 0.2), (QList<ByteSpan>{{0, 20 * kMb}, {20 * kMb, 100 * kMb}}));
    }

    void splitCoversEveryByteOnce()
    {
        const QList<ByteSpan> spans{{0, 40 * kMb}, {1'000 * kMb, 2'000 * kMb + 7}};
        const QList<ByteSpan> parts = PartialDownload::split(spans, 4);
        qint64 a = 0, b = 0;
        for (const ByteSpan &s : spans) a += s.length();
        for (const ByteSpan &s : parts) b += s.length();
        QCOMPARE(b, a);
        for (int i = 1; i < parts.size(); ++i) QVERIFY(parts[i - 1].end <= parts[i].start);
        QCOMPARE(parts.last().end, spans.last().end);
    }

    void theRestStartsAMarginBeforeThePosition()
    {
        const auto [fraction, fromMs] = PartialDownload::restFrom(entry(60));
        QVERIFY(qAbs(fraction - 0.43) < 1e-9);
        // Half the margin before the position: 60 min - 3.5% of 120 min.
        QCOMPARE(fromMs, 60 * 60'000LL - 252'000);
    }

    void littleWatchedDownloadsAllOfIt()
    {
        QCOMPARE(PartialDownload::restFrom(entry(15)), (QPair<double, qint64>{0, 0}));
        QCOMPARE(PartialDownload::restFrom(entry(10, 0)), (QPair<double, qint64>{0, 0}));
    }
};

QTEST_GUILESS_MAIN(PartialDownloadTest)
#include "PartialDownloadTest.moc"
