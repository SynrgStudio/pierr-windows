#include "PartialDownload.h"

#include <algorithm>

namespace PartialDownload {
namespace {
/** At least this much of the file's beginning is saved. */
constexpr qint64 kHead = 32LL * 1024 * 1024;
/** How far before the position the saved part starts, as a fraction of the file: the position's
 *  place in the file is a guess (the bitrate varies), so it is generous. */
constexpr double kMargin = 0.07;
/** Below this, the whole video downloads: the part left out would be small. */
constexpr double kMin = 0.1;
}

QList<ByteSpan> ranges(qint64 size, double fromFraction)
{
    const qint64 start = std::clamp<qint64>(qint64(double(size) * fromFraction), 0, size);
    const qint64 head = std::min(start, std::max(kHead, size / 100));
    QList<ByteSpan> spans;
    for (const ByteSpan &s : {ByteSpan{0, head}, ByteSpan{start, size}})
        if (s.length() > 0) spans.append(s);
    return spans;
}

QList<ByteSpan> split(const QList<ByteSpan> &spans, int count)
{
    qint64 total = 0;
    for (const ByteSpan &s : spans) total += s.length();
    const qint64 step = std::max<qint64>(1, total / count);
    QList<ByteSpan> parts;
    for (const ByteSpan &s : spans)
        for (qint64 at = s.start; at < s.end; at += step) parts.append({at, std::min(at + step, s.end)});
    return parts;
}

QPair<double, qint64> restFrom(const ProgressEntry &entry)
{
    if (entry.durationMs <= 0 || entry.finished()) return {0, 0};
    const double from = entry.fraction() - kMargin;
    if (from < kMin) return {0, 0};
    return {from, std::max<qint64>(0, entry.positionMs - qint64(double(entry.durationMs) * kMargin / 2))};
}

}
