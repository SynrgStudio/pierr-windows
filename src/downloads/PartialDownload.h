#pragma once

#include "Progress.h"

#include <QList>
#include <QPair>

/**
 * "Download the rest": the parts of a video a download saves when only the rest of it is wanted
 * (from a little before where it was left). Same numbers as the Android app.
 */
namespace PartialDownload {

/** Bytes [start, end) of a file. */
struct ByteSpan
{
    qint64 start = 0, end = 0;
    qint64 length() const { return end - start; }
    bool operator==(const ByteSpan &) const = default;
};

/** What a download of only the rest of a [size]-byte file saves: the beginning (at least 32 MB, or
 *  1%: headers, fonts), and from [fromFraction] to the end. */
QList<ByteSpan> ranges(qint64 size, double fromFraction);

/** [spans] cut into about [count] pieces of similar size, for readers working at once. */
QList<ByteSpan> split(const QList<ByteSpan> &spans, int count);

/** Where "download the rest" of [entry] starts in the file (0: the whole of it, when little was
 *  watched), and the earliest position that is safe to play then (half the margin before where it
 *  was left). */
QPair<double, qint64> restFrom(const ProgressEntry &entry);

}
