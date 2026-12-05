#pragma once

#include "Async.h"
#include "PieceRanges.h"
#include "Progress.h"
#include "TrackerList.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QSet>

#include <QCoro/QCoroTask>

#include <memory>

struct TorrentStream
{
    QString url;
    int torrentId = -1;
    QString fileName;
    int fileIdx = 0;
    qint64 length = 0;
};

struct TorrentStats
{
    qint64 downloadBps = 0;
    int peers = 0;
    double progress = 0;
    QString state;
};

/** How far a download's file is, and where rqbit is writing it. */
struct FileProgress
{
    qint64 done = 0, total = 0, downloadBps = 0;
    int peers = 0;
    QString file;
    bool complete() const { return total > 0 && done >= total; }
};

/**
 * Streams torrents with rqbit (the same librqbit 9.1 as the Android app), run as its own process
 * with its HTTP API on 127.0.0.1: add a magnet, then play /torrents/{id}/stream/{file} (Range
 * requests, with piece priority following the playback position). rqbit ends with the app (a
 * Windows job object). If another rqbit holds the DHT port, it starts without DHT persistence.
 */
class TorrentEngine : public QObject
{
    Q_OBJECT
public:
    explicit TorrentEngine(QObject *parent = nullptr);
    ~TorrentEngine() override;

    /** False when rqbit.exe isn't next to the app. */
    bool available() const;
    bool isStreaming(int torrentId) const { return m_streaming.contains(torrentId); }

    QCoro::Task<TorrentStream> open(SavedStream stream);
    /** Like open(), for a download: the torrent keeps running until forget() (or pause()). */
    QCoro::Task<TorrentStream> openForDownload(SavedStream stream);
    /** Like openForDownload(), with no file selected: only what is read through the stream's url
     *  downloads (rqbit fetches the pieces a stream reads, selected or not). For saving part of a file. */
    QCoro::Task<TorrentStream> openForPartialDownload(SavedStream stream);
    /** Starts a torrent the user is likely to play next, so its metadata, peers and first pieces
     *  are there if they do. Paused after a minute unless played; playing another one, or warming
     *  more than two, pauses it. */
    void warmUp(const SavedStream &stream);
    QCoro::Task<void> pause(int torrentId);
    /** Drops the torrent from the session but keeps its files. */
    QCoro::Task<void> forget(int torrentId);
    QCoro::Task<FileProgress> fileProgress(int torrentId, int fileIdx);
    QCoro::Task<std::optional<TorrentStats>> stats(int torrentId);
    /** The parts of a file already on disk, as [start, end) fractions of it (the seek bar's
     *  "loaded" marks). Empty when rqbit can't say. */
    QCoro::Task<QList<QPair<double, double>>> haveRanges(int torrentId, int fileIdx);
    /** A .torrent file the user opened: the next add() of its hash starts from it. */
    void keepMetadata(const QString &infoHash, const QByteArray &bytes);
    /** Stops downloading but keeps the data, so reopening the same source is instant. */
    QCoro::Task<void> close(int torrentId);

private:
    struct Warm
    {
        QString hash;
        int torrentId = -1;
        bool cancelled = false;
    };

    QCoro::Task<int> ensureStarted();
    QCoro::Task<int> launch(QStringList options);
    QCoro::Task<QJsonObject> call(QByteArray verb, QString path, QByteArray body = {}, QByteArray contentType = {}, int timeoutMs = 90'000);
    QCoro::Task<TorrentStream> add(SavedStream stream);
    void saveMetadata(int torrentId, const QString &hash);
    void cancelWarm(const std::shared_ptr<Warm> &warm);
    void pruneCache();
    QString base() const { return QStringLiteral("http://127.0.0.1:%1").arg(m_port); }

    QString m_outputDir;
    QString m_stateDir;
    QString m_metadataDir;
    /** The public trackers added to every magnet: fetched from ngosang/trackerslist, or the built-in ones. */
    TrackerList m_trackers;
    QProcess *m_process = nullptr;
    int m_port = -1;
    QString m_error;
    QStringList m_log;
    Async::Mutex m_startLock;
    /** Torrents a download is using: closing the player must not pause them. */
    QSet<int> m_pinned;
    /** Torrents the player has open. */
    QSet<int> m_streaming;
    /** Warmed-up torrents, oldest first. */
    QList<std::shared_ptr<Warm>> m_warm;
    /** By "torrentId:fileIdx". */
    QHash<QString, PieceLayout> m_layouts;
};
