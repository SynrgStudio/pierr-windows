#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <QCoro/QCoroTask>

#include <functional>
#include <optional>

/**
 * The public trackers added to every torrent. Trackers die, and a list built into the app can only
 * change with a release, so this one comes from ngosang/trackerslist ("best": the ones that
 * answered in its daily check), kept in a file and asked again every few days. Until the first
 * answer, and whenever it can't be read, the list built into the app is used.
 *
 * A tracker only puts peers of a torrent in touch: it never sees the data. What one can see is the
 * IP address and which torrent: the same as the built-in list. Each line is checked (udp, http or
 * https with a host) and at most Max are kept, so a broken or altered list can't do more.
 */
class TrackerList
{
public:
    /** Downloads a URL, or throws. */
    using Fetch = std::function<QCoro::Task<QByteArray>(QUrl)>;

    TrackerList(QString cacheFile, QStringList builtIn, Fetch fetch, QStringList sources = Sources,
                qint64 maxAgeMs = 3LL * 24 * 3'600'000, std::function<qint64()> now = {});

    /** The trackers to add right now: the last list fetched, or the built-in one. */
    QStringList current();
    /** Fetches the list again if the saved one is older than maxAgeMs (or missing). */
    QCoro::Task<void> refresh();

    /** The announce URLs in a text (one per line, blank lines and # comments skipped). */
    static QStringList parse(const QString &text);

    /** The same list from GitHub and two mirrors, tried in this order. */
    static const QStringList Sources;
    /** More trackers than this adds little: the DHT finds peers too. */
    static constexpr int Max = 30;

private:
    std::optional<QStringList> read() const;
    qint64 now() const;

    QString m_cacheFile;
    QStringList m_builtIn;
    Fetch m_fetch;
    QStringList m_sources;
    qint64 m_maxAgeMs;
    std::function<qint64()> m_now;
    std::optional<QStringList> m_cached;
};
