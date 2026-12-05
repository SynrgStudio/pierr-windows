#pragma once

#include "Devices.h"
#include "Downloads.h"

#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <QCoro/QCoroTask>

class StremioAccount;
class SettingsRepository;

/**
 * "Download on…" with the account (Devices has the format): this computer's card, the other
 * devices, sending a download to one and starting the ones sent here. StremioSync hands it the
 * library on every pull.
 */
class DeviceLink : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    /** The account's other devices that take downloads: [{id, name, platform, computer}]. */
    Q_PROPERTY(QVariantList others READ othersQml NOTIFY othersChanged)
    /** The name this computer gets when none is set. */
    Q_PROPERTY(QString defaultName READ defaultName CONSTANT)
public:
    DeviceLink(StremioAccount *account, SettingsRepository *settings, Downloads *downloads, QObject *parent = nullptr);

    /** This install's id, made on first use. */
    QString id();
    /** The name the other devices show for this one. */
    QString name() const;
    QString defaultName() const;
    const QList<Devices::Device> &others() const { return m_others; }
    QVariantList othersQml() const;

    /** From a pull, with every library item: refreshes the others, writes this computer's card
     *  when it changed or is a day old, and queues the downloads sent here. */
    QCoro::Task<void> onLibrary(QList<QJsonObject> items);
    /** Sends [item]'s video and source to the device [deviceId]; it starts on its next pull. Throws
     *  when the account can't be reached. */
    QCoro::Task<void> send(QString deviceId, DownloadItem item);
    /** The name or the "take downloads" switch changed: tell the other devices, once typing stops. */
    Q_INVOKABLE void announce();

Q_SIGNALS:
    void othersChanged();
    /** Downloads [from] another device sent here, already queued. */
    void received(const QList<DownloadItem> &items, const QString &from);

private:
    QJsonObject card(qint64 now);

    StremioAccount *m_account;
    SettingsRepository *m_settings;
    Downloads *m_downloads;
    QList<Devices::Device> m_others;
    QTimer m_announce;
};
