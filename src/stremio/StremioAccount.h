#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

#include <optional>

#include <QCoro/QCoroTask>

class SettingsRepository;
class AddonRepository;

/** The Stremio account: brings over the addons and holds the library calls. */
class StremioAccount
{
public:
    StremioAccount(SettingsRepository *settings, AddonRepository *addons) : m_settings(settings), m_addons(addons) {}

    /** Library items ("libraryItem" collection): all of them, or just [ids]. */
    QCoro::Task<QList<QJsonObject>> libraryGet(QStringList ids = {});
    /** The time of the newest change in the library (epoch ms), from datastoreMeta (each item's id
     *  and modification time, without the items): a cheap way to tell whether a pull is needed. */
    QCoro::Task<std::optional<qint64>> libraryNewestChange();
    /** Writes whole library items (the server replaces each one by its _id). */
    QCoro::Task<void> libraryPut(QList<QJsonObject> items);
    QCoro::Task<void> login(QString email, QString password);
    /** Replaces the addon list with the account's collection, keeping local on/off switches. */
    QCoro::Task<int> syncAddons();
    void logout();

private:
    QCoro::Task<QJsonValue> call(QString method, QJsonObject body);
    QString requireAuth() const;

    SettingsRepository *m_settings;
    AddonRepository *m_addons;
};
