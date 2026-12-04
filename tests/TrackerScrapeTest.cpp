#include "TrackerScrape.h"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QNetworkDatagram>
#include <QTest>
#include <QUdpSocket>
#include <QtEndian>

namespace {
/** A UDP tracker on loopback that answers connect and scrape requests with fixed counts. */
class FakeTracker
{
public:
    enum class Mode { Answers, Silent, Refuses };
    static constexpr quint64 Connection = 0x123456789abcULL;

    explicit FakeTracker(QHash<QString, Swarm> counts, Mode mode = Mode::Answers) : m_counts(std::move(counts)), m_mode(mode)
    {
        m_socket.bind(QHostAddress::LocalHost, 0);
        QObject::connect(&m_socket, &QUdpSocket::readyRead, [this] { answer(); });
    }

    QString url() const { return QStringLiteral("udp://127.0.0.1:%1/announce").arg(m_socket.localPort()); }
    QList<int> scrapeSizes;

private:
    void answer()
    {
        while (m_socket.hasPendingDatagrams()) {
            const QNetworkDatagram d = m_socket.receiveDatagram();
            const QByteArray in = d.data();
            if (m_mode == Mode::Silent || in.size() < 16) continue;
            const quint64 connection = qFromBigEndian<quint64>(in.constData());
            const quint32 action = qFromBigEndian<quint32>(in.constData() + 8);
            const quint32 transaction = qFromBigEndian<quint32>(in.constData() + 12);
            QByteArray out;
            if (action == 0 && connection == 0x41727101980ULL) {
                out = word(0) + word(transaction) + QByteArray(8, Qt::Uninitialized);
                qToBigEndian<quint64>(Connection, out.data() + 8);
            } else if (action == 2 && connection == Connection && m_mode == Mode::Refuses) {
                out = word(3) + word(transaction) + "nope!";
            } else if (action == 2 && connection == Connection) {
                const int count = int((in.size() - 16) / 20);
                scrapeSizes.append(count);
                out = word(2) + word(transaction);
                for (int i = 0; i < count; ++i) {
                    const Swarm s = m_counts.value(QString::fromLatin1(in.mid(16 + i * 20, 20).toHex()));
                    out += word(s.seeders) + word(0) + word(s.leechers);
                }
            } else {
                continue;
            }
            m_socket.writeDatagram(out, d.senderAddress(), d.senderPort());
        }
    }

    static QByteArray word(quint32 v)
    {
        QByteArray b(4, Qt::Uninitialized);
        qToBigEndian<quint32>(v, b.data());
        return b;
    }

    QUdpSocket m_socket;
    QHash<QString, Swarm> m_counts;
    Mode m_mode;
};

QString hash(int n) { return QStringLiteral("%1").arg(n, 40, 16, QLatin1Char('0')); }
}

class TrackerScrapeTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void countsComeBackPerTorrent()
    {
        FakeTracker tracker({{hash(1), {20, 3}}, {hash(2), {0, 0}}});
        TrackerScrape scrape({tracker.url()});
        const auto result = QCoro::waitFor(scrape.scrape({hash(1).toUpper(), hash(2), QStringLiteral("not a hash")}));
        const QHash<QString, Swarm> expected{{hash(1), {20, 3}}, {hash(2), {0, 0}}};
        QCOMPARE(result, expected);
    }

    void theHighestCountAcrossTrackersWins()
    {
        FakeTracker a({{hash(1), {4, 9}}});
        FakeTracker b({{hash(1), {12, 1}}});
        TrackerScrape scrape({a.url(), b.url()});
        const auto result = QCoro::waitFor(scrape.scrape({hash(1)}));
        QCOMPARE(result.value(hash(1)), Swarm({12, 9}));
    }

    void aTrackerThatDoesNotAnswerOrRefusesIsLeftOut()
    {
        FakeTracker silent({}, FakeTracker::Mode::Silent);
        FakeTracker refusing({}, FakeTracker::Mode::Refuses);
        FakeTracker good({{hash(1), {7, 2}}});
        QElapsedTimer timer;
        timer.start();
        TrackerScrape scrape({silent.url(), refusing.url(), good.url()}, 300);
        const auto result = QCoro::waitFor(scrape.scrape({hash(1)}));
        const QHash<QString, Swarm> expected{{hash(1), {7, 2}}};
        QCOMPARE(result, expected);
        QVERIFY2(timer.elapsed() < 2'000, qPrintable(QString::number(timer.elapsed())));
        // Nobody answered for it at all: missing, not 0.
        TrackerScrape onlySilent({silent.url()}, 300);
        QVERIFY(QCoro::waitFor(onlySilent.scrape({hash(1)})).isEmpty());
    }

    void aLongListGoesInSeveralRequests()
    {
        QStringList hashes;
        QHash<QString, Swarm> counts;
        for (int i = 1; i <= 150; ++i) {
            hashes.append(hash(i));
            counts.insert(hash(i), {1, 1});
        }
        FakeTracker tracker(counts);
        TrackerScrape scrape({tracker.url()});
        QCOMPARE(QCoro::waitFor(scrape.scrape(hashes)).size(), 150);
        QCOMPARE(tracker.scrapeSizes, QList<int>({70, 70, 10}));
    }
};

QTEST_GUILESS_MAIN(TrackerScrapeTest)
#include "TrackerScrapeTest.moc"
