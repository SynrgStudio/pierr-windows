#pragma once

#include <QHash>
#include <QObject>
#include <QVariantMap>

class QTcpServer;
class QTcpSocket;

/**
 * A small HTTP server on the computer's network address, so a TV can fetch what plays here: the
 * torrent engine's stream (only reachable on 127.0.0.1), a downloaded file, a link that needs the
 * addon's headers, and subtitles converted for the TV. Only what is published is served, each item
 * under a random token; nothing else on the computer is reachable.
 */
class LanServer : public QObject
{
    Q_OBJECT
public:
    struct Item
    {
        enum class Kind { Upstream, LocalFile, Bytes } kind;
        QString url;          // Upstream
        QVariantMap headers;  // Upstream
        QString file;         // LocalFile
        QByteArray data;      // Bytes
        QString mime;
    };

    explicit LanServer(QObject *parent = nullptr);

    /** Serves [item] and returns its address on the local network, or "" without one. */
    QString publish(const Item &item, const QString &extension);
    /** Stops serving everything (casting ended). */
    void stop();
    /** This computer's IPv4 address on the local network (Wi-Fi or cable), which a TV can reach. */
    static QString lanAddress();

private:
    void handle(QTcpSocket *socket);
    void respond(QTcpSocket *socket, int code, const QByteArray &message, const QList<QPair<QByteArray, QByteArray>> &headers);
    void serveFile(QTcpSocket *socket, const Item &item, const QByteArray &range, bool head);
    void serveUpstream(QTcpSocket *socket, const Item &item, const QByteArray &range, bool head);

    QTcpServer *m_server = nullptr;
    QHash<QString, Item> m_items;
};
