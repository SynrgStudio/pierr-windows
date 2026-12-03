#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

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
