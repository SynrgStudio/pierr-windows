#include "Dlna.h"

#include "Async.h"
#include "Http.h"

#include <QDateTime>
#include <QHostAddress>
#include <QNetworkDatagram>
#include <QRegularExpression>
#include <QSet>
#include <QUdpSocket>
#include <QUrl>

namespace {
const QString kAvTransport = QStringLiteral("urn:schemas-upnp-org:service:AVTransport:1");

QString tag(const QString &xml, const QString &name)
{
    const QRegularExpression rx(QStringLiteral(R"(<(?:\w+:)?%1(?:\s[^>]*)?>(.*?)</(?:\w+:)?%1>)").arg(name), QRegularExpression::DotMatchesEverythingOption);
    const auto m = rx.match(xml);
    return m.hasMatch() ? m.captured(1).trimmed() : QString();
}

QString escape(QString text) { return text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("\"", "&quot;"); }
QString unescape(QString text) { return text.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&amp;", "&"); }

/** "1:02:03" for UPnP. */
QString clock(qint64 ms)
{
    const qint64 s = ms / 1000;
    return QStringLiteral("%1:%2:%3").arg(s / 3600).arg((s % 3600) / 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
}

/** "1:02:03" or "1:02:03.500" in ms; NOT_IMPLEMENTED gives null. */
std::optional<qint64> millis(const QString &text)
{
    const QStringList parts = text.section('.', 0, 0).split(':');
    if (parts.size() != 3) return std::nullopt;
    bool a = false, b = false, c = false;
    const qint64 h = parts[0].toLongLong(&a), m = parts[1].toLongLong(&b), s = parts[2].toLongLong(&c);
    if (!a || !b || !c) return std::nullopt;
    return (h * 3600 + m * 60 + s) * 1000;
}

QCoro::Task<QString> action(DlnaDevice device, QString name, QString args)
{
    const QString body = "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
        "<s:Body><u:" + name + " xmlns:u=\"" + kAvTransport + "\"><InstanceID>0</InstanceID>" + args + "</u:" + name + "></s:Body></s:Envelope>";
    const QByteArray answer = co_await Http::instance().post(QUrl(device.avTransport), body.toUtf8(), "text/xml; charset=\"utf-8\"",
        {{"SOAPACTION", ("\"" + kAvTransport + "#" + name + "\"").toUtf8()}}, 8'000);
    co_return QString::fromUtf8(answer);
}
}

QCoro::Task<QList<DlnaDevice>> Dlna::discover(int timeoutMs)
{
    QUdpSocket socket;
    socket.bind(QHostAddress::AnyIPv4, 0, QUdpSocket::ShareAddress);
    for (const char *st : {"urn:schemas-upnp-org:device:MediaRenderer:1", "urn:schemas-upnp-org:service:AVTransport:1"}) {
        const QByteArray message = QByteArray("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: ") + st + "\r\n\r\n";
        for (int i = 0; i < 2; ++i) socket.writeDatagram(message, QHostAddress("239.255.255.250"), 1900);
    }
    static const QRegularExpression location(QStringLiteral(R"(^location:\s*(\S+))"), QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption);
    QSet<QString> found;
    const qint64 until = QDateTime::currentMSecsSinceEpoch() + timeoutMs;
    while (QDateTime::currentMSecsSinceEpoch() < until) {
        co_await Async::sleep(100);
        while (socket.hasPendingDatagrams()) {
            const QString text = QString::fromLatin1(socket.receiveDatagram().data());
            const auto m = location.match(text);
            if (m.hasMatch()) found.insert(m.captured(1).trimmed());
        }
    }
    QList<DlnaDevice> devices;
    QSet<QString> udns;
    for (const QString &loc : found) {
        std::optional<DlnaDevice> d;
        try {
            d = co_await describe(loc);
        } catch (...) {
        }
        if (d && !udns.contains(d->udn)) {
            udns.insert(d->udn);
            devices.append(*d);
        }
    }
    co_return devices;
}

QCoro::Task<std::optional<DlnaDevice>> Dlna::describe(QString location)
{
    const QString xml = QString::fromUtf8(co_await Http::instance().get(QUrl(location), {}, 5'000));
    const QString name = tag(xml, "friendlyName");
    if (name.isEmpty()) co_return std::nullopt;
    QString udn = tag(xml, "UDN");
    if (udn.isEmpty()) udn = location;
    const QString urlBase = tag(xml, "URLBase");
    const QUrl base(urlBase.isEmpty() ? location : urlBase);
    static const QRegularExpression service(QStringLiteral("<service>.*?</service>"), QRegularExpression::DotMatchesEverythingOption);
    auto it = service.globalMatch(xml);
    while (it.hasNext()) {
        const QString s = it.next().captured();
        if (!tag(s, "serviceType").contains("AVTransport")) continue;
        const QString control = tag(s, "controlURL");
        if (control.isEmpty()) co_return std::nullopt;
        co_return DlnaDevice{udn, unescape(name), base.resolved(QUrl(control)).toString()};
    }
    co_return std::nullopt;
}

QCoro::Task<void> Dlna::load(DlnaDevice device, QString url, QString title, QString mime, QString subtitleUrl)
{
    QString res = "<res protocolInfo=\"http-get:*:" + mime + ":DLNA.ORG_OP=01;DLNA.ORG_CI=0;DLNA.ORG_FLAGS=01700000000000000000000000000000\">" + escape(url) + "</res>";
    // Samsung's way of taking an external subtitle; other TVs ignore it.
    if (!subtitleUrl.isEmpty()) res += "<sec:CaptionInfoEx sec:type=\"srt\">" + escape(subtitleUrl) + "</sec:CaptionInfoEx>";
    const QString didl = "<DIDL-Lite xmlns=\"urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\" "
        "xmlns:upnp=\"urn:schemas-upnp-org:metadata-1-0/upnp/\" xmlns:sec=\"http://www.sec.co.kr/\">"
        "<item id=\"0\" parentID=\"-1\" restricted=\"1\"><dc:title>" + escape(title) + "</dc:title>"
        "<upnp:class>object.item.videoItem</upnp:class>" + res + "</item></DIDL-Lite>";
    try {
        co_await action(device, "Stop", "");
    } catch (...) {
    }
    co_await action(device, "SetAVTransportURI", "<CurrentURI>" + escape(url) + "</CurrentURI><CurrentURIMetaData>" + escape(didl) + "</CurrentURIMetaData>");
}

QCoro::Task<void> Dlna::play(DlnaDevice device) { co_await action(device, "Play", "<Speed>1</Speed>"); }
QCoro::Task<void> Dlna::pause(DlnaDevice device) { co_await action(device, "Pause", ""); }
QCoro::Task<void> Dlna::stop(DlnaDevice device) { co_await action(device, "Stop", ""); }
QCoro::Task<void> Dlna::seek(DlnaDevice device, qint64 ms) { co_await action(device, "Seek", "<Unit>REL_TIME</Unit><Target>" + clock(ms) + "</Target>"); }

QCoro::Task<std::optional<QPair<qint64, qint64>>> Dlna::position(DlnaDevice device)
{
    const QString xml = co_await action(device, "GetPositionInfo", "");
    const auto pos = millis(tag(xml, "RelTime"));
    if (!pos) co_return std::nullopt;
    co_return QPair<qint64, qint64>(*pos, millis(tag(xml, "TrackDuration")).value_or(0));
}

QCoro::Task<QString> Dlna::state(DlnaDevice device) { co_return tag(co_await action(device, "GetTransportInfo", ""), "CurrentTransportState"); }
