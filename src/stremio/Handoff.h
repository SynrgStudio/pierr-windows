#pragma once

#include "Progress.h"

#include <QJsonValue>
#include <QList>

#include <optional>

/**
 * "Keep watching here": something left part-way on another device signed in to the same Stremio
 * account (Pierr on the phone, Stremio). No server of its own: a pull that brings a position newer
 * than ours marks the entry `elsewhere`, and the newest one of the last day is offered (the Home
 * card, a notification). The rules, apart from the network and the screens.
 */
namespace Handoff {
/** How long something left on another device is offered here. */
constexpr qint64 WindowMs = 24 * 3600'000LL;

/** The account's position, watched at [watchedAt], is newer than [local] (by more than [skewMs]):
 *  a pull takes it. Pushes send the entry's own time, so our plays never come back as newer. */
bool remoteIsNewer(const std::optional<ProgressEntry> &local, qint64 watchedAt, qint64 skewMs);
/** Takes the account's position into [entry]. Past the start, it was left on another device. */
void takeRemote(ProgressEntry &entry, qint64 timeOffset, qint64 duration, qint64 watchedAt);
/** The newest entry left part-way elsewhere in the last [WindowMs], if any. */
std::optional<ProgressEntry> pick(const QList<ProgressEntry> &entries, qint64 now);
/** The newest change in datastoreMeta's answer (rows of [id, mtime], mtime in ms or ISO 8601). */
std::optional<qint64> newestChange(const QJsonValue &result);
/** "42:10", "1:02:03". */
QString clock(qint64 ms);
}
