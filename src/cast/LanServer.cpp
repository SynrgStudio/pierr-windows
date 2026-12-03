#include "LanServer.h"

#include "Http.h"

#include <QFile>
#include <QNetworkInterface>
#include <QNetworkReply>
#include <QPointer>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>

namespace {
using Headers_ = QList<QPair<QByteArray, QByteArray>>;

/** What TVs expect with a video: byte ranges, and DLNA's "this can be streamed and seeked" flags. */
Headers_ mediaHeaders(const QString &mime)
{
    return {
        {"Content-Type", mime.toLatin1()},
        {"Accept-Ranges", "bytes"},
        {"transferMode.dlna.org", "Streaming"},
        {"contentFeatures.dlna.org", "DLNA.ORG_OP=01;DLNA.ORG_CI=0;DLNA.ORG_FLAGS=01700000000000000000000000000000"},
    };
}

/** "bytes=100-" or "bytes=100-200" within [length]. */
std::optional<QPair<qint64, qint64>> parseRange(const QByteArray &header, qint64 length)
{
    if (!header.startsWith("bytes=") || length <= 0) return std::nullopt;
    const QByteArray first = header.mid(6).split(',').first();
    const int dash = int(first.indexOf('-'));
    if (dash < 0) return std::nullopt;
    bool okA = false, okB = false;
    const qint64 a = first.left(dash).toLongLong(&okA), b = first.mid(dash + 1).toLongLong(&okB);
    if (okA) return QPair<qint64, qint64>(std::clamp<qint64>(a, 0, length - 1), std::clamp<qint64>(okB ? b : length - 1, std::clamp<qint64>(a, 0, length - 1), length - 1));
    if (okB) return QPair<qint64, qint64>(std::max<qint64>(0, length - b), length - 1);
    return std::nullopt;
}

constexpr qint64 kChunk = 256 * 1024;
}

LanServer::LanServer(QObject *parent) : QObject(parent) {}

QString LanServer::lanAddress()
{
    // Checks on this computer only (scripts/fake-tv.py), so no firewall prompt comes up.
    const QString forced = qEnvironmentVariable("PIERR_LAN_HOST");
    if (!forced.isEmpty()) return forced;
    QString fallback;
    for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning) || (flags & QNetworkInterface::IsLoopBack)) continue;
        if (iface.type() == QNetworkInterface::Virtual) continue;
        for (const QNetworkAddressEntry &e : iface.addressEntries()) {
            const QHostAddress ip = e.ip();
            if (ip.protocol() != QAbstractSocket::IPv4Protocol || !ip.isPrivateUse()) continue;
            // Wi-Fi or cable first; anything else (VPNs, virtual adapters) only if nothing better.
            if (iface.type() == QNetworkInterface::Wifi || iface.type() == QNetworkInterface::Ethernet) return ip.toString();
            if (fallback.isEmpty()) fallback = ip.toString();
        }
    }
    return fallback;
}

QString LanServer::publish(const Item &item, const QString &extension)
{
    const QString host = lanAddress();
    if (host.isEmpty()) return {};
    if (!m_server) {
        m_server = new QTcpServer(this);
        m_server->listen(qEnvironmentVariableIsSet("PIERR_LAN_HOST") ? QHostAddress(host) : QHostAddress(QHostAddress::AnyIPv4), 0);
        connect(m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = m_server->nextPendingConnection()) {
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
                connect(s, &QTcpSocket::readyRead, this, [this, s] { handle(s); });
            }
        });
    }
    QByteArray token(12, Qt::Uninitialized);
    for (char &c : token) c = char(QRandomGenerator::system()->bounded(256));
    const QString key = QString::fromLatin1(token.toHex());
    m_items.insert(key, item);
    return QStringLiteral("http://%1:%2/%3.%4").arg(host).arg(m_server->serverPort()).arg(key, extension);
}

void LanServer::stop()
{
    m_items.clear();
    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
}

void LanServer::respond(QTcpSocket *socket, int code, const QByteArray &message, const Headers_ &headers)
{
    QByteArray out = "HTTP/1.1 " + QByteArray::number(code) + " " + message + "\r\n";
    out += "Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Headers: *\r\nConnection: close\r\n";
    for (const auto &[k, v] : headers) out += k + ": " + v + "\r\n";
    out += "\r\n";
    socket->write(out);
}

void LanServer::handle(QTcpSocket *socket)
{
    // The whole request head first (TVs send it in one go).
    if (socket->property("handled").toBool() || !socket->canReadLine()) return;
    const QByteArray all = socket->peek(16384);
    if (!all.contains("\r\n\r\n")) return;
    socket->setProperty("handled", true);
    const QList<QByteArray> lines = socket->readAll().split('\n');
    const QList<QByteArray> request = lines.value(0).trimmed().split(' ');
    QHash<QByteArray, QByteArray> headers;
    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines[i].trimmed();
        const int colon = int(line.indexOf(':'));
        if (colon > 0) headers.insert(line.left(colon).trimmed().toLower(), line.mid(colon + 1).trimmed());
    }
    const QByteArray method = request.value(0);
    const QString token = QString::fromLatin1(request.value(1)).section('/', -1).section('.', 0, 0).section('?', 0, 0);
    if (method == "OPTIONS") {
        respond(socket, 204, "No Content", {});
        socket->disconnectFromHost();
        return;
    }
    const auto it = m_items.constFind(token);
    if (it == m_items.constEnd() || (method != "GET" && method != "HEAD")) {
        respond(socket, 404, "Not Found", {{"Content-Length", "0"}});
        socket->disconnectFromHost();
        return;
    }
    const bool head = method == "HEAD";
    const Item item = *it;
    switch (item.kind) {
    case Item::Kind::Bytes:
        respond(socket, 200, "OK", {{"Content-Type", item.mime.toLatin1()}, {"Content-Length", QByteArray::number(item.data.size())}});
        if (!head) socket->write(item.data);
        socket->disconnectFromHost();
        break;
    case Item::Kind::LocalFile: serveFile(socket, item, headers.value("range"), head); break;
    case Item::Kind::Upstream: serveUpstream(socket, item, headers.value("range"), head); break;
    }
}

void LanServer::serveFile(QTcpSocket *socket, const Item &item, const QByteArray &range, bool head)
{
    auto file = new QFile(item.file, socket);
    if (!file->open(QIODevice::ReadOnly)) {
        respond(socket, 404, "Not Found", {{"Content-Length", "0"}});
        socket->disconnectFromHost();
        return;
    }
    const qint64 length = file->size();
    const auto r = parseRange(range, length);
    const qint64 start = r ? r->first : 0, end = r ? r->second : length - 1;
    Headers_ h = mediaHeaders(item.mime);
    h.append({"Content-Length", QByteArray::number(end - start + 1)});
    if (r) h.append({"Content-Range", "bytes " + QByteArray::number(start) + "-" + QByteArray::number(end) + "/" + QByteArray::number(length)});
    respond(socket, r ? 206 : 200, r ? "Partial Content" : "OK", h);
    if (head) {
        socket->disconnectFromHost();
        return;
    }
    file->seek(start);
    auto left = std::make_shared<qint64>(end - start + 1);
    // Written as the TV reads it, a chunk at a time.
    auto pump = [socket, file, left] {
        while (*left > 0 && socket->bytesToWrite() < 2 * kChunk) {
            const QByteArray chunk = file->read(std::min(kChunk, *left));
            if (chunk.isEmpty()) {
                *left = 0;
                break;
            }
            socket->write(chunk);
            *left -= chunk.size();
        }
        if (*left <= 0 && socket->bytesToWrite() == 0) socket->disconnectFromHost();
    };
    connect(socket, &QTcpSocket::bytesWritten, socket, pump);
    pump();
}

void LanServer::serveUpstream(QTcpSocket *socket, const Item &item, const QByteArray &range, bool head)
{
    QNetworkRequest request{QUrl(item.url)};
    for (auto it = item.headers.begin(); it != item.headers.end(); ++it) request.setRawHeader(it.key().toUtf8(), it.value().toString().toUtf8());
    if (!range.isEmpty()) request.setRawHeader("Range", range);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    QNetworkReply *reply = head ? Http::instance().network()->head(request) : Http::instance().network()->get(request);
    reply->setReadBufferSize(4 * kChunk);
    QPointer<QTcpSocket> guard(socket);
    auto started = std::make_shared<bool>(false);
    auto begin = [this, guard, reply, item, started] {
        if (*started || !guard) return;
        *started = true;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        Headers_ h = mediaHeaders(item.mime);
        if (reply->hasRawHeader("Content-Length")) h.append({"Content-Length", reply->rawHeader("Content-Length")});
        if (reply->hasRawHeader("Content-Range")) h.append({"Content-Range", reply->rawHeader("Content-Range")});
        QByteArray reason = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toByteArray();
        if (reason.isEmpty()) reason = status ? QByteArray("OK") : QByteArray("Bad Gateway");
        respond(guard, status ? status : 502, reason, h);
    };
    // Reads from upstream only as fast as the TV takes it.
    auto pump = [guard, reply, begin] {
        begin();
        if (!guard) return;
        while (guard->bytesToWrite() < 2 * kChunk && reply->bytesAvailable() > 0) guard->write(reply->read(kChunk));
    };
    connect(reply, &QNetworkReply::metaDataChanged, socket, begin);
    connect(reply, &QNetworkReply::readyRead, socket, pump);
    connect(socket, &QTcpSocket::bytesWritten, reply, pump);
    connect(reply, &QNetworkReply::finished, socket, [guard, reply, begin] {
        begin();
        if (guard) {
            while (reply->bytesAvailable() > 0) guard->write(reply->read(kChunk));
            guard->disconnectFromHost();
        }
        reply->deleteLater();
    });
    // The TV hung up (it seeks by reconnecting): stop fetching.
    connect(socket, &QTcpSocket::disconnected, reply, [reply] { reply->abort(); });
}
