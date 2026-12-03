#include "PieceRanges.h"

#include <QTest>

class PieceRangesTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void pieceLengthIsThePowerOfTwo()
    {
        // 10 MiB + 1 byte in 1 MiB pieces: 11 pieces.
        const PieceLayout l = PieceLayout::of({10 * 1048576 + 1}, 0, 11);
        QCOMPARE(l.pieceLength, 1048576);
        QCOMPARE(l.offset, 0);
    }

    void secondFileStartsAfterTheFirst()
    {
        // A 1 MiB sample, then the movie; 16 KiB pieces.
        const PieceLayout l = PieceLayout::of({1048576, 4 * 1048576}, 1, 320);
        QCOMPARE(l.pieceLength, 16384);
        QCOMPARE(l.offset, 1048576);
        QCOMPARE(l.length, 4 * 1048576);
    }

    void runsOfPiecesBecomeFractions()
    {
        // 8 pieces of 16 KiB, one file: pieces 0-1 and 6 (bits 1100 0010).
        const PieceLayout l{16384, 0, 8 * 16384};
        const auto r = haveRanges(QByteArray(1, char(0b11000010)), l);
        QCOMPARE(r.size(), 2);
        QCOMPARE(r[0].first, 0.0);
        QCOMPARE(r[0].second, 0.25);
        QCOMPARE(r[1].first, 0.75);
        QCOMPARE(r[1].second, 0.875);
    }

    void onlyThisFilesPieces()
    {
        // The file is pieces 8-15 (the second byte); the first file's pieces don't count.
        const PieceLayout l{16384, 8 * 16384, 8 * 16384};
        QByteArray bits;
        bits.append(char(0xFF));
        bits.append(char(0x0F));
        const auto r = haveRanges(bits, l);
        QCOMPARE(r.size(), 1);
        QCOMPARE(r[0].first, 0.5);
        QCOMPARE(r[0].second, 1.0);
    }

    void allThere()
    {
        const PieceLayout l = PieceLayout::of({3 * 16384 + 100}, 0, 4);
        const auto r = haveRanges(QByteArray(1, char(0xF0)), l);
        QCOMPARE(r.size(), 1);
        QCOMPARE(r[0].first, 0.0);
        QCOMPARE(r[0].second, 1.0);
    }
};

QTEST_GUILESS_MAIN(PieceRangesTest)
#include "PieceRangesTest.moc"
