#include "Handoff.h"

#include <QDateTime>
#include <QJsonArray>

#include <algorithm>

bool Handoff::remoteIsNewer(const std::optional<ProgressEntry> &local, qint64 watchedAt, qint64 skewMs)
{
    return !local || local->updatedAt < watchedAt - skewMs;
}

void Handoff::takeRemote(ProgressEntry &entry, qint64 timeOffset, qint64 duration, qint64 watchedAt)
{
    entry.positionMs = timeOffset;
    entry.durationMs = duration;
    entry.updatedAt = watchedAt;
    // Newer than anything played here: it was left on another device.
    entry.elsewhere = timeOffset > 0;
}

std::optional<ProgressEntry> Handoff::pick(const QList<ProgressEntry> &entries, qint64 now)
{
    std::optional<ProgressEntry> best;
    for (const ProgressEntry &e : entries) {
        if (!e.elsewhere || e.positionMs <= 0 || e.finished() || now - e.updatedAt >= WindowMs) continue;
        if (!best || e.updatedAt > best->updatedAt) best = e;
    }
    return best;
}

std::optional<qint64> Handoff::newestChange(const QJsonValue &result)
{
    std::optional<qint64> newest;
    for (const QJsonValue &row : result.toArray()) {
        const QJsonValue time = row.toArray().at(1);
        std::optional<qint64> ms;
        if (time.isDouble()) ms = qint64(time.toDouble());
        else if (time.isString()) {
            const QDateTime t = QDateTime::fromString(time.toString(), Qt::ISODateWithMs);
            if (t.isValid()) ms = t.toMSecsSinceEpoch();
        }
        if (ms && (!newest || *ms > *newest)) newest = ms;
    }
    return newest;
}

QString Handoff::clock(qint64 ms)
{
    const qint64 s = std::max<qint64>(0, ms / 1000);
    const qint64 h = s / 3600, m = s % 3600 / 60, sec = s % 60;
    const auto two = [](qint64 n) { return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0')); };
    return h > 0 ? QStringLiteral("%1:%2:%3").arg(h).arg(two(m), two(sec)) : QStringLiteral("%1:%2").arg(m).arg(two(sec));
}
