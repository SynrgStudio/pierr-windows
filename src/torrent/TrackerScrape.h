#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

#include <QCoro/QCoroTask>

#include <memory>

/** A torrent's swarm as a tracker counts it right now. */
struct Swarm
{
    int seeders = 0, leechers = 0;
    bool operator==(const Swarm &) const = default;
};

/**
 * Live seed and peer counts from public trackers (UDP "scrape", BEP 15). The count an addon shows
 * is what it saw when it indexed the torrent, which can be months old.
 *
 * One request per tracker covers up to PerRequest torrents, so a whole stream list takes a couple
 * of round trips. Trackers are asked at once and the highest count wins: each one only knows the
 * peers that announce to it. Peers found only through the DHT aren't counted anywhere, so a 0 is
 * almost always a dead torrent, but not always.
 */
class TrackerScrape
{
public:
    /** BEP 15 suggests about 74 torrents per scrape, to stay under a safe packet size. */
    static constexpr int PerRequest = 70;
    /** Large public trackers that answer scrapes; most torrents from Stremio addons list them. */
    static const QStringList DefaultTrackers;

    /** [stepTimeoutMs]: how long each step (connect, then scrape) waits for a tracker's answer. */
    explicit TrackerScrape(QStringList trackers = DefaultTrackers, int stepTimeoutMs = 1'500);

    /** Counts for [infoHashes] (40 hex characters; others are skipped), keyed by lowercase hash.
     *  A torrent no tracker answered for is missing from the result (not 0). */
    QCoro::Task<QHash<QString, Swarm>> scrape(QStringList infoHashes);

    /** Tracker -> connection id and when it was given (ms since the epoch). */
    using Connections = QHash<QString, QPair<quint64, qint64>>;

private:
    QStringList m_trackers;
    int m_stepTimeoutMs;
    /** Shared with the requests in flight, so they can outlive this object safely. */
    std::shared_ptr<Connections> m_connections = std::make_shared<Connections>();
};
