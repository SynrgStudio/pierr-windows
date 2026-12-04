#include "StreamFallback.h"

#include <algorithm>
#include <climits>

namespace {
/** A torrent with at least this many seeds right now counts as healthy. */
constexpr int kHealthySeeds = 5;
}

QString StreamFallback::identity(const SavedStream &stream)
{
    // Hashes come in either case (a saved source, an addon's list): the swarm is the same.
    if (!stream.infoHash.isEmpty()) return stream.infoHash.toLower();
    return stream.url;
}

QList<StreamOption> StreamFallback::withLiveSeeds(QList<StreamOption> options, const QHash<QString, Swarm> &swarms)
{
    if (swarms.isEmpty()) return options;
    for (StreamOption &o : options) {
        if (o.saved.infoHash.isEmpty()) continue;
        const auto live = swarms.constFind(o.saved.infoHash.toLower());
        if (live != swarms.constEnd()) o.seeders = live->seeders;
    }
    return options;
}

std::optional<StreamOption> StreamFallback::next(const QList<StreamOption> &options, const SavedStream &current, const QSet<QString> &tried, bool torrents)
{
    const QString currentId = identity(current);
    std::optional<int> quality;
    for (const StreamOption &o : options)
        if (identity(o.saved) == currentId) {
            quality = o.qualityRank;
            break;
        }
    QList<StreamOption> candidates;
    for (const StreamOption &o : options) {
        const QString id = identity(o.saved);
        if (id.isEmpty() || tried.contains(id) || id == currentId || o.tags.contains(QStringLiteral("CAM"))) continue;
        bool ok = false;
        switch (o.kind) {
        case Stream::Kind::Direct: ok = true; break;
        // An unknown count (-1) may still be fine; a 0 from the trackers is a dead swarm.
        case Stream::Kind::Torrent: ok = torrents && o.seeders != 0; break;
        case Stream::Kind::External: ok = false; break;
        }
        if (ok) candidates.append(o);
    }
    const auto healthy = [](const StreamOption &o) { return o.kind == Stream::Kind::Direct || o.seeders >= kHealthySeeds; };
    const auto sameQuality = [&](const StreamOption &o) { return quality && o.qualityRank == *quality; };
    const auto seeds = [](const StreamOption &o) { return o.kind == Stream::Kind::Direct ? INT_MAX : std::max(o.seeders, 0); };
    std::stable_sort(candidates.begin(), candidates.end(), [&](const StreamOption &a, const StreamOption &b) {
        if (healthy(a) != healthy(b)) return healthy(a);
        if (sameQuality(a) != sameQuality(b)) return sameQuality(a);
        if (a.qualityRank != b.qualityRank) return a.qualityRank > b.qualityRank;
        return seeds(a) > seeds(b);
    });
    if (candidates.isEmpty()) return std::nullopt;
    return candidates.first();
}
