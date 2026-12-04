#include "TrackerScrape.h"

#include "Async.h"

#include <QCoro/QCoroAbstractSocket>
#include <QCoro/QCoroSignal>

#include <QDateTime>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QNetworkDatagram>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QUdpSocket>
#include <QUrl>
#include <QtEndian>

#include <chrono>
#include <optional>
#include <vector>

const QStringList TrackerScrape::DefaultTrackers = {
    QStringLiteral("udp://tracker.opentrackr.org:1337/announce"),
    QStringLiteral("udp://open.stealth.si:80/announce"),
    QStringLiteral("udp://tracker.torrent.eu.org:451/announce"),
    QStringLiteral("udp://open.demonii.com:1337/announce"),
};

namespace {
constexpr quint64 kProtocolId = 0x41727101980ULL;
constexpr quint32 kConnect = 0;
constexpr quint32 kScrape = 2;
/** A connection id is good for a minute (BEP 15). */
constexpr qint64 kConnectionTtlMs = 60'000;
/** Looking up a tracker's name can take longer than the tracker takes to answer. */
constexpr int kLookupMs = 3'000;

using Connections = TrackerScrape::Connections;

QByteArray header(quint64 connection, quint32 action, quint32 transaction)
{
    QByteArray out(16, Qt::Uninitialized);
    qToBigEndian<quint64>(connection, out.data());
    qToBigEndian<quint32>(action, out.data() + 8);
    qToBigEndian<quint32>(transaction, out.data() + 12);
    return out;
}

quint32 actionOf(const QByteArray &reply) { return qFromBigEndian<quint32>(reply.constData()); }

/**
 * Sends [request] and returns the answer to its [transaction] (at least the 8 bytes of action and
 * transaction: an error answer, action 3, is short), or nothing within [timeoutMs]. A late answer
 * to an earlier request is skipped.
 */
QCoro::Task<std::optional<QByteArray>> exchange(QUdpSocket *socket, QByteArray request, quint32 transaction, int timeoutMs)
{
    socket->write(request);
    QElapsedTimer timer;
    timer.start();
    while (true) {
        while (socket->hasPendingDatagrams()) {
            const QByteArray reply = socket->receiveDatagram().data();
            if (reply.size() >= 8 && qFromBigEndian<quint32>(reply.constData() + 4) == transaction) co_return reply;
        }
        const qint64 left = timeoutMs - timer.elapsed();
        if (left <= 0) co_return std::nullopt;
        // Nothing comes when the tracker is silent, or the port refused it (ICMP): both time out.
        if (!co_await qCoro(socket, &QIODevice::readyRead, std::chrono::milliseconds(left))) co_return std::nullopt;
    }
}

QCoro::Task<std::optional<quint64>> connectionId(QUdpSocket *socket, QString tracker, std::shared_ptr<Connections> connections, int timeoutMs)
{
    const auto known = connections->constFind(tracker);
    if (known != connections->constEnd() && QDateTime::currentMSecsSinceEpoch() - known->second < kConnectionTtlMs) co_return known->first;
    const quint32 transaction = QRandomGenerator::global()->generate();
    const auto reply = co_await exchange(socket, header(kProtocolId, kConnect, transaction), transaction, timeoutMs);
    if (!reply || reply->size() < 16 || actionOf(*reply) != kConnect) co_return std::nullopt;
    const quint64 id = qFromBigEndian<quint64>(reply->constData() + 8);
    connections->insert(tracker, {id, QDateTime::currentMSecsSinceEpoch()});
    co_return id;
}

/** One tracker's counts for [hashes], PerRequest at a time; what it never answered is left out. */
QCoro::Task<QHash<QString, Swarm>> scrapeOne(QString tracker, QStringList hashes, std::shared_ptr<Connections> connections, int stepTimeoutMs)
{
    const QUrl url(tracker);
    if (url.scheme() != QLatin1String("udp") || url.host().isEmpty() || url.port() <= 0) co_return {};
    QUdpSocket socket;
    const QHostAddress literal(url.host());
    // A tracker on this computer (the tests' fake one) is asked from loopback only, so nothing
    // opens on the network.
    if (literal.isLoopback()) socket.bind(literal.protocol() == QAbstractSocket::IPv6Protocol ? QHostAddress::LocalHostIPv6 : QHostAddress::LocalHost, 0);
    // A name goes to its IPv4 address: a tracker's IPv6 one often leads nowhere from a home network.
    const auto protocol = literal.isNull() ? QAbstractSocket::IPv4Protocol : QAbstractSocket::AnyIPProtocol;
    // A UDP "connect" sends nothing: it looks the name up and fixes where datagrams go.
    if (!co_await qCoro(socket).connectToHost(url.host(), quint16(url.port()), QIODevice::ReadWrite, protocol, std::chrono::milliseconds(kLookupMs))) co_return {};

    QHash<QString, Swarm> result;
    for (qsizetype from = 0; from < hashes.size(); from += TrackerScrape::PerRequest) {
        const QStringList chunk = hashes.mid(from, TrackerScrape::PerRequest);
        const auto connection = co_await connectionId(&socket, tracker, connections, stepTimeoutMs);
        if (!connection) break;
        const quint32 transaction = QRandomGenerator::global()->generate();
        QByteArray request = header(*connection, kScrape, transaction);
        for (const QString &hash : chunk) request += QByteArray::fromHex(hash.toLatin1());
        const auto reply = co_await exchange(&socket, request, transaction, stepTimeoutMs);
        if (!reply) break;
        if (actionOf(*reply) != kScrape) {
            // An error (action 3), often a stale connection id: ask for a new one next time.
            connections->remove(tracker);
            break;
        }
        // Per torrent: seeders, completed, leechers.
        for (qsizetype i = 0; i < chunk.size() && 8 + (i + 1) * 12 <= reply->size(); ++i) {
            const char *at = reply->constData() + 8 + i * 12;
            result.insert(chunk[i], {std::max(0, qFromBigEndian<qint32>(at)), std::max(0, qFromBigEndian<qint32>(at + 8))});
        }
    }
    co_return result;
}
}

TrackerScrape::TrackerScrape(QStringList trackers, int stepTimeoutMs) : m_trackers(std::move(trackers)), m_stepTimeoutMs(stepTimeoutMs) {}

QCoro::Task<QHash<QString, Swarm>> TrackerScrape::scrape(QStringList infoHashes)
{
    static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{40}$"));
    QStringList hashes;
    QSet<QString> seen;
    for (const QString &raw : infoHashes) {
        const QString hash = raw.toLower();
        if (hex.match(hash).hasMatch() && !seen.contains(hash)) {
            seen.insert(hash);
            hashes.append(hash);
        }
    }
    if (hashes.isEmpty()) co_return {};
    // All trackers at once (a task runs from its call); one failing only leaves its counts out.
    std::vector<QCoro::Task<QHash<QString, Swarm>>> asks;
    for (const QString &tracker : m_trackers) asks.push_back(Async::orDefault(scrapeOne(tracker, hashes, m_connections, m_stepTimeoutMs)));
    QHash<QString, Swarm> merged;
    for (auto &ask : asks) {
        const QHash<QString, Swarm> answer = co_await ask;
        for (auto it = answer.begin(); it != answer.end(); ++it) {
            const auto known = merged.constFind(it.key());
            if (known == merged.constEnd()) merged.insert(it.key(), it.value());
            else merged.insert(it.key(), {std::max(known->seeders, it->seeders), std::max(known->leechers, it->leechers)});
        }
    }
    co_return merged;
}
