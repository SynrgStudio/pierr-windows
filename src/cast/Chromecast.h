#pragma once

#include "Dlna.h"

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QSslSocket>
#include <QTimer>

#include <QCoro/QCoroTask>

/**
 * Google's Chromecasts and Google TVs, without Google's library: mDNS finds them
 * (_googlecast._tcp), and the Cast protocol drives them: JSON messages in a small protobuf
 * envelope over TLS to port 8009. The Default Media Receiver plays the video, which it fetches from
 * LanServer like a DLNA TV does.
 */
namespace Chromecast {
/** Asks the network for Chromecasts for [timeoutMs]. Their DlnaDevice has [cast] set. */
QCoro::Task<QList<DlnaDevice>> discover(int timeoutMs = 3'000);

/** The protocol's envelope (CastMessage): exposed for the tests. */
struct Message
{
    QString source, destination, ns, payload;
};
QByteArray encode(const Message &message);
/** One message from [bytes] (without the 4-byte length); nullopt if it isn't one. */
std::optional<Message> decode(const QByteArray &bytes);
/** An mDNS answer's Chromecast: name, id and port (the address is the answer's sender). */
std::optional<DlnaDevice> parseAnswer(const QByteArray &packet, const QString &sender);
}

/** One connection to a Chromecast, while Pierr casts to it. */
class ChromecastSession : public QObject
{
    Q_OBJECT
public:
    struct Status
    {
        /** PLAYING, PAUSED, BUFFERING or IDLE (stopped, finished or failed). */
        QString playerState;
        qint64 positionMs = 0, durationMs = 0;
    };

    ChromecastSession(QString host, quint16 port, QObject *parent = nullptr);
    ~ChromecastSession() override;

    /** Connects, opens the media receiver and loads [url] from [startMs]; false if it didn't take it. */
    QCoro::Task<bool> load(QString url, QString mime, QString title, QString image, QString subtitleUrl, qint64 startMs);
    void play();
    void pause();
    void seek(qint64 ms);
    /** Stops the video and closes the receiver. */
    void stop();
    const Status &status() const { return m_status; }
    bool connected() const { return m_socket.state() == QAbstractSocket::ConnectedState; }

Q_SIGNALS:
    void statusChanged();
    /** A message from the Chromecast (its payload, parsed). */
    void received(const QJsonObject &payload);

private:
    void send(const QString &ns, const QString &destination, QJsonObject payload);
    int nextRequest() { return ++m_requestId; }
    /** Sends and waits for the answer to it (by requestId); empty on timeout. */
    QCoro::Task<QJsonObject> request(QString ns, QString destination, QJsonObject payload, int timeoutMs = 10'000);
    void readMessages();
    void handle(const QJsonObject &payload);
    void media(const QString &type, QJsonObject extra = {});

    QString m_host;
    quint16 m_port;
    QSslSocket m_socket;
    QByteArray m_buffer;
    QTimer m_heartbeat;
    QTimer m_statusPoll;
    int m_requestId = 0;
    QString m_transportId, m_sessionId;
    int m_mediaSessionId = -1;
    Status m_status;
};
