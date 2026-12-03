#include "Chromecast.h"

#include "Async.h"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkDatagram>
#include <QPointer>
#include <QSet>
#include <QUdpSocket>
#include <QtEndian>

#include <QCoro/QCoroSignal>

#include <chrono>

namespace {
const QString kConnection = QStringLiteral("urn:x-cast:com.google.cast.tp.connection");
const QString kHeartbeat = QStringLiteral("urn:x-cast:com.google.cast.tp.heartbeat");
const QString kReceiver = QStringLiteral("urn:x-cast:com.google.cast.receiver");
const QString kMedia = QStringLiteral("urn:x-cast:com.google.cast.media");
const QString kSender = QStringLiteral("sender-pierr");
const QString kPlatform = QStringLiteral("receiver-0");
/** Google's Default Media Receiver. */
const QString kDefaultReceiver = QStringLiteral("CC1AD845");

// --- Protobuf, the little the envelope needs ---------------------------------------------------

void varint(QByteArray &out, quint64 v)
{
    do {
        quint8 b = v & 0x7F;
        v >>= 7;
        if (v) b |= 0x80;
        out.append(char(b));
    } while (v);
}

void stringField(QByteArray &out, int field, const QByteArray &bytes)
{
    varint(out, quint64(field) << 3 | 2);
    varint(out, quint64(bytes.size()));
    out.append(bytes);
}

std::optional<quint64> readVarint(const QByteArray &in, qsizetype &pos)
{
    quint64 v = 0;
    for (int shift = 0; shift < 64 && pos < in.size(); shift += 7) {
        const quint8 b = quint8(in[pos++]);
        v |= quint64(b & 0x7F) << shift;
        if (!(b & 0x80)) return v;
    }
    return std::nullopt;
}

// --- DNS, the little mDNS needs -----------------------------------------------------------------

/** A name at [pos] (following compression pointers); [pos] moves past it. */
QString readName(const QByteArray &p, qsizetype &pos)
{
    QStringList labels;
    qsizetype at = pos;
    bool jumped = false;
    for (int guard = 0; guard < 64 && at < p.size(); ++guard) {
        const quint8 len = quint8(p[at]);
        if (len == 0) {
            if (!jumped) pos = at + 1;
            return labels.join('.');
        }
        if ((len & 0xC0) == 0xC0) {
            if (at + 1 >= p.size()) break;
            if (!jumped) pos = at + 2;
            jumped = true;
            at = ((len & 0x3F) << 8) | quint8(p[at + 1]);
            continue;
        }
        if (at + 1 + len > p.size()) break;
        labels.append(QString::fromUtf8(p.mid(at + 1, len)));
        at += 1 + len;
    }
    pos = p.size();
    return {};
}

quint16 u16(const QByteArray &p, qsizetype pos) { return pos + 2 <= p.size() ? qFromBigEndian<quint16>(p.constData() + pos) : 0; }

QByteArray query()
{
    QByteArray q;
    q.append("\x00\x00\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00", 12);
    for (const char *label : {"_googlecast", "_tcp", "local"}) {
        q.append(char(qstrlen(label)));
        q.append(label);
    }
    q.append('\0');
    // PTR, class IN with the "unicast answer" bit: the answer comes back to this socket.
    q.append("\x00\x0C\x80\x01", 4);
    return q;
}
}

QByteArray Chromecast::encode(const Message &m)
{
    QByteArray body;
    varint(body, 1 << 3 | 0);
    varint(body, 0);  // CASTV2_1_0
    stringField(body, 2, m.source.toUtf8());
    stringField(body, 3, m.destination.toUtf8());
    stringField(body, 4, m.ns.toUtf8());
    varint(body, 5 << 3 | 0);
    varint(body, 0);  // STRING
    stringField(body, 6, m.payload.toUtf8());
    QByteArray framed(4, '\0');
    qToBigEndian<quint32>(quint32(body.size()), framed.data());
    return framed + body;
}

std::optional<Chromecast::Message> Chromecast::decode(const QByteArray &in)
{
    Message m;
    qsizetype pos = 0;
    while (pos < in.size()) {
        const auto key = readVarint(in, pos);
        if (!key) return std::nullopt;
        const int field = int(*key >> 3), wire = int(*key & 7);
        if (wire == 0) {
            if (!readVarint(in, pos)) return std::nullopt;
        } else if (wire == 2) {
            const auto len = readVarint(in, pos);
            if (!len || pos + qsizetype(*len) > in.size()) return std::nullopt;
            const QString text = QString::fromUtf8(in.mid(pos, qsizetype(*len)));
            pos += qsizetype(*len);
            if (field == 2) m.source = text;
            else if (field == 3) m.destination = text;
            else if (field == 4) m.ns = text;
            else if (field == 6) m.payload = text;
        } else {
            return std::nullopt;
        }
    }
    return m;
}

std::optional<DlnaDevice> Chromecast::parseAnswer(const QByteArray &p, const QString &sender)
{
    if (p.size() < 12) return std::nullopt;
    const int questions = u16(p, 4);
    const int records = u16(p, 6) + u16(p, 8) + u16(p, 10);
    qsizetype pos = 12;
    for (int i = 0; i < questions; ++i) {
        readName(p, pos);
        pos += 4;
    }
    DlnaDevice device;
    device.cast = true;
    device.host = sender;
    bool isCast = false;
    QString id, address;
    for (int i = 0; i < records && pos < p.size(); ++i) {
        const QString name = readName(p, pos);
        const quint16 type = u16(p, pos);
        const quint16 length = u16(p, pos + 8);
        const qsizetype data = pos + 10;
        if (data + length > p.size()) break;
        if (name.contains(QLatin1String("_googlecast._tcp"))) isCast = true;
        if (type == 16) {  // TXT: key=value strings
            for (qsizetype at = data; at < data + length;) {
                const int len = quint8(p[at]);
                const QString entry = QString::fromUtf8(p.mid(at + 1, len));
                at += 1 + len;
                if (entry.startsWith(QLatin1String("fn="))) device.name = entry.mid(3);
                else if (entry.startsWith(QLatin1String("id="))) id = entry.mid(3);
            }
        } else if (type == 33 && length >= 6) {  // SRV: priority, weight, port, target
            device.port = u16(p, data + 4);
        } else if (type == 1 && length == 4) {  // A
            address = QHostAddress(qFromBigEndian<quint32>(p.constData() + data)).toString();
        }
        pos = data + length;
    }
    if (!isCast || (id.isEmpty() && device.name.isEmpty())) return std::nullopt;
    if (device.host.isEmpty()) device.host = address;
    if (device.host.isEmpty()) return std::nullopt;
    device.udn = "cast:" + (id.isEmpty() ? device.name : id);
    if (device.name.isEmpty()) device.name = "Chromecast";
    return device;
}

QCoro::Task<QList<DlnaDevice>> Chromecast::discover(int timeoutMs)
{
    QUdpSocket socket;
    socket.bind(QHostAddress::AnyIPv4, 0);
    QList<DlnaDevice> found;
    QSet<QString> seen;
    QElapsedTimer timer;
    timer.start();
    int sent = 0;
    while (timer.elapsed() < timeoutMs) {
        // Asked twice: a packet can get lost on Wi-Fi.
        if (sent < 2 && timer.elapsed() >= sent * 1'000) {
            socket.writeDatagram(query(), QHostAddress(QStringLiteral("224.0.0.251")), 5353);
            ++sent;
        }
        while (socket.hasPendingDatagrams()) {
            const QNetworkDatagram d = socket.receiveDatagram();
            QHostAddress from = d.senderAddress();
            bool ok = false;
            const QHostAddress v4(from.toIPv4Address(&ok));
            const auto device = parseAnswer(d.data(), ok ? v4.toString() : from.toString());
            if (device && !seen.contains(device->udn)) {
                seen.insert(device->udn);
                found.append(*device);
            }
        }
        co_await Async::sleep(100);
    }
    co_return found;
}

// --- A session ------------------------------------------------------------------------------------

ChromecastSession::ChromecastSession(QString host, quint16 port, QObject *parent) : QObject(parent), m_host(std::move(host)), m_port(port)
{
    // Chromecasts present their own certificate; the network is the user's.
    m_socket.setPeerVerifyMode(QSslSocket::VerifyNone);
    connect(&m_socket, &QSslSocket::readyRead, this, &ChromecastSession::readMessages);
    connect(&m_socket, &QSslSocket::disconnected, this, [this] {
        m_heartbeat.stop();
        m_statusPoll.stop();
        m_status.playerState = QStringLiteral("IDLE");
        Q_EMIT statusChanged();
    });
    m_heartbeat.setInterval(5'000);
    connect(&m_heartbeat, &QTimer::timeout, this, [this] { send(kHeartbeat, kPlatform, {{"type", "PING"}}); });
    m_statusPoll.setInterval(1'000);
    connect(&m_statusPoll, &QTimer::timeout, this, [this] { media(QStringLiteral("GET_STATUS")); });
}

ChromecastSession::~ChromecastSession() { m_socket.abort(); }

void ChromecastSession::send(const QString &ns, const QString &destination, QJsonObject payload)
{
    if (m_socket.state() != QAbstractSocket::ConnectedState) return;
    m_socket.write(Chromecast::encode({kSender, destination, ns, QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact))}));
}

QCoro::Task<QJsonObject> ChromecastSession::request(QString ns, QString destination, QJsonObject payload, int timeoutMs)
{
    const int id = nextRequest();
    payload["requestId"] = id;
    QPointer<ChromecastSession> self(this);
    send(ns, destination, payload);
    QElapsedTimer timer;
    timer.start();
    while (self && timer.elapsed() < timeoutMs) {
        const auto answer = co_await qCoro(self.data(), &ChromecastSession::received, std::chrono::milliseconds(timeoutMs - timer.elapsed()));
        if (!answer) break;
        if ((*answer)["requestId"].toInt() == id) co_return *answer;
    }
    co_return {};
}

void ChromecastSession::readMessages()
{
    m_buffer += m_socket.readAll();
    while (m_buffer.size() >= 4) {
        const quint32 length = qFromBigEndian<quint32>(m_buffer.constData());
        if (length > 4 * 1024 * 1024) {
            m_socket.abort();
            return;
        }
        if (m_buffer.size() < qsizetype(4 + length)) return;
        const auto message = Chromecast::decode(m_buffer.mid(4, length));
        m_buffer.remove(0, 4 + length);
        if (!message) continue;
        const QJsonObject payload = QJsonDocument::fromJson(message->payload.toUtf8()).object();
        if (message->ns == kHeartbeat && payload["type"].toString() == QLatin1String("PING")) {
            send(kHeartbeat, message->source, {{"type", "PONG"}});
            continue;
        }
        if (message->ns == kConnection && payload["type"].toString() == QLatin1String("CLOSE") && message->source == m_transportId) {
            m_statusPoll.stop();
            m_status.playerState = QStringLiteral("IDLE");
            Q_EMIT statusChanged();
            continue;
        }
        handle(payload);
        Q_EMIT received(payload);
    }
}

void ChromecastSession::handle(const QJsonObject &payload)
{
    if (payload["type"].toString() != QLatin1String("MEDIA_STATUS")) return;
    const QJsonArray list = payload["status"].toArray();
    if (list.isEmpty()) return;
    const QJsonObject s = list.first().toObject();
    if (s.contains("mediaSessionId")) m_mediaSessionId = s["mediaSessionId"].toInt();
    m_status.playerState = s["playerState"].toString(m_status.playerState);
    if (s.contains("currentTime")) m_status.positionMs = qint64(s["currentTime"].toDouble() * 1000);
    const double duration = s["media"].toObject()["duration"].toDouble();
    if (duration > 0) m_status.durationMs = qint64(duration * 1000);
    Q_EMIT statusChanged();
}

void ChromecastSession::media(const QString &type, QJsonObject extra)
{
    if (m_transportId.isEmpty() || m_mediaSessionId < 0) return;
    extra["type"] = type;
    extra["mediaSessionId"] = m_mediaSessionId;
    extra["requestId"] = nextRequest();
    send(kMedia, m_transportId, extra);
}

QCoro::Task<bool> ChromecastSession::load(QString url, QString mime, QString title, QString image, QString subtitleUrl, qint64 startMs)
{
    QPointer<ChromecastSession> self(this);
    m_socket.connectToHostEncrypted(m_host, m_port);
    if (!(co_await qCoro(&m_socket, &QSslSocket::encrypted, std::chrono::milliseconds(8'000))) || !self) co_return false;
    send(kConnection, kPlatform, {{"type", "CONNECT"}});
    m_heartbeat.start();

    // The media receiver: opened, or the one already open.
    const QJsonObject launched = co_await request(kReceiver, kPlatform, {{"type", "LAUNCH"}, {"appId", kDefaultReceiver}}, 20'000);
    if (!self) co_return false;
    for (const QJsonValue &app : launched["status"].toObject()["applications"].toArray()) {
        if (app.toObject()["appId"].toString() != kDefaultReceiver) continue;
        m_transportId = app.toObject()["transportId"].toString();
        m_sessionId = app.toObject()["sessionId"].toString();
    }
    if (m_transportId.isEmpty()) co_return false;
    send(kConnection, m_transportId, {{"type", "CONNECT"}});

    QJsonObject metadata{{"metadataType", 0}, {"title", title}};
    if (image.startsWith(QLatin1String("http"))) metadata["images"] = QJsonArray{QJsonObject{{"url", image}}};
    QJsonObject mediaInfo{{"contentId", url}, {"contentType", mime}, {"streamType", "BUFFERED"}, {"metadata", metadata}};
    QJsonObject load{{"type", "LOAD"}, {"autoplay", true}, {"currentTime", startMs / 1000.0}, {"media", mediaInfo}};
    if (!subtitleUrl.isEmpty()) {
        mediaInfo["tracks"] = QJsonArray{QJsonObject{{"trackId", 1}, {"type", "TEXT"}, {"trackContentId", subtitleUrl}, {"trackContentType", "text/vtt"}, {"subtype", "SUBTITLES"}, {"name", "Subtitles"}}};
        mediaInfo["textTrackStyle"] = QJsonObject{{"backgroundColor", "#00000000"}, {"edgeType", "OUTLINE"}, {"edgeColor", "#000000FF"}, {"foregroundColor", "#FFFFFFFF"}};
        load["media"] = mediaInfo;
        load["activeTrackIds"] = QJsonArray{1};
    }
    const QJsonObject answer = co_await request(kMedia, m_transportId, load, 30'000);
    if (!self || answer["type"].toString() != QLatin1String("MEDIA_STATUS")) co_return false;
    m_statusPoll.start();
    co_return true;
}

void ChromecastSession::play() { media(QStringLiteral("PLAY")); }

void ChromecastSession::pause() { media(QStringLiteral("PAUSE")); }

void ChromecastSession::seek(qint64 ms) { media(QStringLiteral("SEEK"), {{"currentTime", ms / 1000.0}, {"resumeState", "PLAYBACK_START"}}); }

void ChromecastSession::stop()
{
    media(QStringLiteral("STOP"));
    if (!m_sessionId.isEmpty()) send(kReceiver, kPlatform, {{"type", "STOP"}, {"sessionId", m_sessionId}, {"requestId", nextRequest()}});
    if (!m_transportId.isEmpty()) send(kConnection, m_transportId, {{"type", "CLOSE"}});
    send(kConnection, kPlatform, {{"type", "CLOSE"}});
    m_heartbeat.stop();
    m_statusPoll.stop();
    m_socket.flush();
    m_socket.disconnectFromHost();
}
