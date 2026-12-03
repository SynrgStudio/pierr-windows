#pragma once

#include "Chromecast.h"
#include "Dlna.h"
#include "LanServer.h"
#include "SubtitleFile.h"

#include <QObject>
#include <QTimer>
#include <QVariantList>

#include <QCoro/QCoroTask>

#include <optional>

/** What is playing on the TV, refreshed every second. */
struct CastState
{
    DlnaDevice device;
    bool connecting = true;
    bool playing = false;
    bool loading = false;
    qint64 positionMs = 0;
    qint64 durationMs = 0;
    bool failed = false;
};

/** What to send: where the video is, and how to present it. */
struct CastMedia
{
    LanServer::Item source;
    QString mime, title;
    /** A poster (http), for the Chromecast's screen. */
    QString image;
    qint64 startMs = 0;
    std::optional<QList<SubtitleCue>> subtitles;
};

/**
 * "Watch on a TV": finds DLNA TVs and Chromecasts on the network, sends the video (through
 * LanServer, since TVs can't reach the torrent engine and often can't do HTTPS) with the subtitle,
 * and mirrors what the TV is doing.
 */
class CastManager : public QObject
{
    Q_OBJECT
public:
    explicit CastManager(QObject *parent = nullptr);

    QList<DlnaDevice> devices() const { return m_devices; }
    bool searching() const { return m_searching; }
    const std::optional<CastState> &state() const { return m_state; }

    /** Looks for TVs while the picker is open (asking again every few seconds). */
    void discover();
    void stopDiscovery();
    /** Sends [media] to [device]; true when the TV took it. */
    QCoro::Task<bool> start(DlnaDevice device, CastMedia media);
    void togglePause();
    void seek(qint64 ms);
    /** Stops the TV and the server; returns where it was, to carry on here. */
    qint64 stop();

    /** The MIME type TVs expect for a file name or link. */
    static QString mimeFor(const QString &name);

Q_SIGNALS:
    void changed();

private:
    void poll();
    void found(const QList<DlnaDevice> &found);

    LanServer m_lan;
    /** The connection to the Chromecast being cast to. */
    std::unique_ptr<ChromecastSession> m_chromecast;
    QList<DlnaDevice> m_devices;
    bool m_searching = false;
    bool m_discovering = false;
    QTimer m_discovery;
    QTimer m_poll;
    int m_failures = 0;
    bool m_polling = false;
    std::optional<CastState> m_state;
};
