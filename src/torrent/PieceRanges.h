#pragma once

#include <QByteArray>
#include <QList>
#include <QPair>

/** Where a file sits among a torrent's pieces. */
struct PieceLayout
{
    qint64 pieceLength = 0, offset = 0, length = 0;

    /** The pieces run over the files one after another; rqbit gives no piece length, so it is the
     *  power of two that makes the piece count (or the plain division if none does). */
    static PieceLayout of(const QList<qint64> &fileLengths, int fileIdx, qint64 pieces);
};

/** The parts of the file that rqbit has, as [start, end) fractions of it, from its bitfield (one
 *  bit per piece, the first piece in the high bit). */
QList<QPair<double, double>> haveRanges(const QByteArray &bits, const PieceLayout &layout);
