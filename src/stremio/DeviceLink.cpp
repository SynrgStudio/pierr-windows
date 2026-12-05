#include "DeviceLink.h"

#include "Async.h"
#include "Settings.h"
#include "StremioAccount.h"

#include <QDateTime>
#include <QSysInfo>
#include <QUuid>

DeviceLink::DeviceLink(StremioAccount *account, SettingsRepository *settings, Downloads *downloads, QObject *parent)
    : QObject(parent), m_account(account), m_settings(settings), m_downloads(downloads)
{
    m_announce.setSingleShot(true);
    m_announce.setInterval(2'000);
    connect(&m_announce, &QTimer::timeout, this, [this] {
        Async::launch([this]() -> QCoro::Task<void> {
            try {
                co_await m_account->libraryPut({card(QDateTime::currentMSecsSinceEpoch())});
            } catch (...) {
            }
        });
    });
}

QString DeviceLink::id()
{
    if (m_settings->current().deviceId.isEmpty()) {
        const QString made = QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_settings->update([&](Settings &s) { if (s.deviceId.isEmpty()) s.deviceId = made; });
    }
    return m_settings->current().deviceId;
}

QString DeviceLink::defaultName() const
{
    // The name Windows shows under Settings > System > About.
    const QString host = QSysInfo::machineHostName();
    return host.isEmpty() ? QStringLiteral("Windows") : host;
}

QString DeviceLink::name() const
{
    const QString set = m_settings->current().deviceName.trimmed();
    return set.isEmpty() ? defaultName() : set;
}

QVariantList DeviceLink::othersQml() const
{
    QVariantList out;
    for (const Devices::Device &d : m_others)
        out.append(QVariantMap{{"id", d.id}, {"name", d.name}, {"platform", d.platform}, {"computer", d.computer()}});
    return out;
}

QJsonObject DeviceLink::card(qint64 now)
{
    return Devices::cardItem(id(), Devices::Card{name(), QStringLiteral("windows"), now, m_settings->current().receiveDownloads}, now);
}

void DeviceLink::announce()
{
    if (m_settings->current().stremioAuthKey.isEmpty()) return;
    m_announce.start();
}

QCoro::Task<void> DeviceLink::onLibrary(QList<QJsonObject> items)
{
    if (m_settings->current().stremioAuthKey.isEmpty()) co_return;
    const QString me = id();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QList<QJsonObject> writes;

    const QHash<QString, Devices::Card> cards = Devices::cards(items);
    const QList<Devices::Device> others = Devices::others(cards, me, now);
    const bool changed = others.size() != m_others.size()
        || !std::equal(others.begin(), others.end(), m_others.begin(), [](const auto &a, const auto &b) { return a.id == b.id && a.name == b.name; });
    m_others = others;
    if (changed) Q_EMIT othersChanged();

    const auto mine = cards.constFind(me);
    if (mine == cards.constEnd() || mine->name != name() || mine->accepts != m_settings->current().receiveDownloads || now - mine->seen > Devices::CardRefreshMs)
        writes.append(card(now));

    QList<DownloadItem> queued;
    QString from;
    for (const auto &[itemId, sent] : Devices::pending(items, me, now)) {
        const bool series = sent.type == QLatin1String("series");
        if (m_settings->current().receiveDownloads && (sent.type == QLatin1String("movie") || (series && sent.season.isValid() && sent.episode.isValid()))) {
            DownloadItem item;
            item.type = series ? Media::Type::Tv : Media::Type::Movie;
            item.tmdbId = sent.tmdbId;
            item.imdbId = sent.imdbId;
            item.season = sent.season;
            item.episode = sent.episode;
            item.id = ProgressEntry::makeKey(item.type, item.tmdbId, item.season, item.episode);
            item.title = sent.title;
            item.episodeTitle = sent.episodeTitle;
            item.poster = sent.poster;
            item.backdrop = sent.backdrop;
            item.still = sent.still;
            item.stream = sent.stream;
            // Already here with the same source (a pull before the "done" got through): leave it be.
            const auto existing = m_downloads->get(item.id);
            if (!existing || existing->status == Download::Status::Failed || !Devices::sameSource(existing->stream, item.stream)) {
                m_downloads->add(item);
                queued.append(item);
                from = sent.from;
            }
        }
        Devices::Sent done = sent;
        done.done = true;
        writes.append(Devices::sendItem(itemId, done, now));
    }

    try {
        co_await m_account->libraryPut(writes);
    } catch (...) {
    }
    if (!queued.isEmpty()) Q_EMIT received(queued, from);
}

QCoro::Task<void> DeviceLink::send(QString deviceId, DownloadItem item)
{
    Devices::Sent sent;
    sent.from = name();
    sent.at = QDateTime::currentMSecsSinceEpoch();
    sent.type = item.type == Media::Type::Tv ? QStringLiteral("series") : QStringLiteral("movie");
    sent.tmdbId = item.tmdbId;
    sent.imdbId = item.imdbId;
    sent.season = item.season;
    sent.episode = item.episode;
    sent.title = item.title;
    sent.episodeTitle = item.episodeTitle;
    sent.poster = item.poster;
    sent.backdrop = item.backdrop;
    sent.still = item.still;
    sent.stream = item.stream;
    co_await m_account->libraryPut({Devices::sendItem(Devices::SendPrefix + deviceId + ":" + item.id, sent, sent.at)});
}
