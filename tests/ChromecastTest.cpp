#include "Chromecast.h"

#include <QTest>
#include <QtEndian>

namespace {
void label(QByteArray &out, const QByteArray &text)
{
    out.append(char(text.size()));
    out.append(text);
}

QByteArray name(std::initializer_list<QByteArray> labels)
{
    QByteArray out;
    for (const QByteArray &l : labels) label(out, l);
    out.append('\0');
    return out;
}

void record(QByteArray &out, const QByteArray &owner, quint16 type, const QByteArray &data)
{
    out += owner;
    char fixed[10];
    qToBigEndian<quint16>(type, fixed);
    qToBigEndian<quint16>(0x8001, fixed + 2);
    qToBigEndian<quint32>(120, fixed + 4);
    qToBigEndian<quint16>(quint16(data.size()), fixed + 8);
    out.append(fixed, 10);
    out += data;
}
}

class ChromecastTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void envelopeRoundTrip()
    {
        const Chromecast::Message m{"sender-0", "receiver-0", "urn:x-cast:com.google.cast.tp.connection", R"({"type":"CONNECT"})"};
        const QByteArray framed = Chromecast::encode(m);
        QCOMPARE(qFromBigEndian<quint32>(framed.constData()), quint32(framed.size() - 4));
        const auto back = Chromecast::decode(framed.mid(4));
        QVERIFY(back);
        QCOMPARE(back->source, m.source);
        QCOMPARE(back->destination, m.destination);
        QCOMPARE(back->ns, m.ns);
        QCOMPARE(back->payload, m.payload);
    }

    void longPayload()
    {
        // Over 127 bytes: the length takes two varint bytes.
        const Chromecast::Message m{"a", "b", "c", QString(300, 'x')};
        QCOMPARE(Chromecast::decode(Chromecast::encode(m).mid(4))->payload.size(), 300);
    }

    void brokenEnvelope() { QVERIFY(!Chromecast::decode(QByteArray("\x12\x50", 2))); }

    void mdnsAnswer()
    {
        QByteArray p(12, '\0');
        qToBigEndian<quint16>(1, p.data() + 6);   // one answer
        qToBigEndian<quint16>(3, p.data() + 10);  // three additional records
        const QByteArray service = name({"_googlecast", "_tcp", "local"});
        const QByteArray instance = name({"Chromecast-abc123", "_googlecast", "_tcp", "local"});
        record(p, service, 12, instance);
        QByteArray txt;
        label(txt, "id=abc123");
        label(txt, "fn=Living Room TV");
        label(txt, "md=Chromecast");
        record(p, instance, 16, txt);
        QByteArray srv(6, '\0');
        qToBigEndian<quint16>(8009, srv.data() + 4);
        srv += name({"abc123", "local"});
        record(p, instance, 33, srv);
        QByteArray a(4, '\0');
        qToBigEndian<quint32>(0xC0A8010A, a.data());  // 192.168.1.10
        record(p, name({"abc123", "local"}), 1, a);

        const auto device = Chromecast::parseAnswer(p, "");
        QVERIFY(device);
        QVERIFY(device->cast);
        QCOMPARE(device->name, QString("Living Room TV"));
        QCOMPARE(device->udn, QString("cast:abc123"));
        QCOMPARE(device->port, quint16(8009));
        QCOMPARE(device->host, QString("192.168.1.10"));
        // The answer's sender wins over the A record.
        QCOMPARE(Chromecast::parseAnswer(p, "10.0.0.5")->host, QString("10.0.0.5"));
    }

    void otherServicesAreIgnored()
    {
        QByteArray p(12, '\0');
        qToBigEndian<quint16>(1, p.data() + 6);
        QByteArray txt;
        label(txt, "fn=Printer");
        record(p, name({"Printer", "_ipp", "_tcp", "local"}), 16, txt);
        QVERIFY(!Chromecast::parseAnswer(p, "10.0.0.7"));
    }
};

QTEST_GUILESS_MAIN(ChromecastTest)
#include "ChromecastTest.moc"
