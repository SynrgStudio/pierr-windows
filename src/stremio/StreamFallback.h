#pragma once

#include "StreamOption.h"
#include "TrackerScrape.h"

#include <QHash>
#include <QSet>

#include <optional>

/**
 * Live seed counts on the sources list, and the source to try when the one playing finds nobody
 * sharing it ("Try another stream" in the player).
 */
namespace StreamFallback {
/** The same torrent is the same swarm, whatever file of it plays: its hash, else the link. */
QString identity(const SavedStream &stream);

/** The addons' seed counts replaced by the trackers' live ones, where a tracker answered. */
QList<StreamOption> withLiveSeeds(QList<StreamOption> options, const QHash<QString, Swarm> &swarms);

/**
 * The source to try instead of [current]: never one already [tried] (by identity()) or a CAM, nor a
 * torrent known to have no seeds, nor a torrent without the engine ([torrents]). Healthy ones first
 * (a link, or a torrent with a few seeds), then the quality that was playing, then higher quality
 * and more seeds. Ties keep the addons' order. [options] should carry live seeds (withLiveSeeds()).
 */
std::optional<StreamOption> next(const QList<StreamOption> &options, const SavedStream &current, const QSet<QString> &tried, bool torrents);
}
