#pragma once

#include "Progress.h"

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QPair>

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

/**
 * The source a title was last played with, carried through the Stremio account so another device
 * resumes with the same one. Stremio drops fields it doesn't know (on the item and in its state)
 * and refuses other collections, so it travels as a hidden library item of its own: `_id`
 * "pierr-stream:<imdb id>", type "other", removed (Stremio's clients don't show it), with the
 * source as JSON in its name. Same format as the Android app (core/stremio/SharedStream.kt).
 */
namespace SharedStream {
inline const QString Prefix = QStringLiteral("pierr-stream:");
/** Worth sharing: a link or a torrent, not a file that only exists on this computer. */
bool shareable(const std::optional<SavedStream> &stream);
/** The hidden item for [imdb], saying [videoId] ("tt…" or "tt…:season:episode") played with [stream]. */
QJsonObject item(const QString &imdb, const QString &videoId, const SavedStream &stream, const QString &nowIso);
/** From the library's items: imdb id -> (video id, source). */
QHash<QString, QPair<QString, SavedStream>> read(const QList<QJsonObject> &items);
/** A source as the Android app writes it (kotlinx): empty fields left out. Also for Devices. */
QJsonObject toJson(const SavedStream &stream);
SavedStream fromJson(const QJsonObject &o);
}
