#include "PieceRanges.h"

#include <algorithm>

PieceLayout PieceLayout::of(const QList<qint64> &fileLengths, int fileIdx, qint64 pieces)
{
    PieceLayout layout;
    qint64 total = 0;
    for (int i = 0; i < fileLengths.size(); ++i) {
        if (i == fileIdx) {
            layout.offset = total;
            layout.length = fileLengths[i];
        }
        total += fileLengths[i];
    }
    if (pieces <= 0 || layout.length <= 0) return {};
    layout.pieceLength = (total + pieces - 1) / pieces;
    for (qint64 p = 16384; p <= (qint64(1) << 30); p <<= 1)
        if ((total + p - 1) / p == pieces) {
            layout.pieceLength = p;
            break;
        }
    return layout;
}

QList<QPair<double, double>> haveRanges(const QByteArray &bits, const PieceLayout &layout)
{
    QList<QPair<double, double>> out;
    if (layout.pieceLength <= 0 || layout.length <= 0) return out;
    const auto has = [&bits](qint64 piece) {
        const qint64 byte = piece / 8;
        return byte < bits.size() && ((uchar(bits[byte]) >> (7 - piece % 8)) & 1);
    };
    const auto fraction = [&layout](qint64 byte) { return std::clamp(double(byte - layout.offset) / layout.length, 0.0, 1.0); };
    const qint64 first = layout.offset / layout.pieceLength;
    const qint64 last = (layout.offset + layout.length - 1) / layout.pieceLength;
    qint64 run = -1;
    for (qint64 piece = first; piece <= last + 1; ++piece) {
        const bool have = piece <= last && has(piece);
        if (have && run < 0) run = piece;
        else if (!have && run >= 0) {
            out.append({fraction(run * layout.pieceLength), fraction(piece * layout.pieceLength)});
            run = -1;
        }
    }
    return out;
}
