#include "StremioAccount.h"

#include "AddonRepository.h"
#include "Handoff.h"
#include "Http.h"
#include "Json.h"
#include "Settings.h"
#include "Strings.h"

#include <QHash>
#include <QJsonDocument>

QString StremioAccount::requireAuth() const
{
    const QString key = m_settings->current().stremioAuthKey;
    if (key.isEmpty()) throw HttpError(0, Strings::get("stremio_not_signed_in"));
    return key;
}

QCoro::Task<QJsonValue> StremioAccount::call(QString method, QJsonObject body)
{
    QByteArray text;
    try {
        text = co_await Http::instance().post(QUrl("https://api.strem.io/api/" + method), QJsonDocument(body).toJson(QJsonDocument::Compact), "application/json");
    } catch (const HttpError &e) {
        // The API answers errors with a JSON body too, but whatever it said, it's a failure here.
        throw HttpError(e.code, e.code == 0 ? Strings::get("stremio_no_response") : e.text);
    }
    const QJsonObject obj = QJsonDocument::fromJson(text).object();
    if (obj.contains("error") && !obj["error"].isNull()) {
        const QJsonValue err = obj["error"];
        const QString message = err.isObject() && err.toObject()["message"].isString()
            ? err.toObject()["message"].toString()
            : QString::fromUtf8(QJsonDocument(QJsonArray{err}).toJson(QJsonDocument::Compact));
        throw HttpError(200, message);
    }
    if (!obj.contains("result")) throw HttpError(200, Strings::get("stremio_unexpected_response"));
    co_return obj["result"];
}

QCoro::Task<QList<QJsonObject>> StremioAccount::libraryGet(QStringList ids)
{
    const QJsonValue result = co_await call("datastoreGet", {
        {"authKey", requireAuth()},
        {"collection", "libraryItem"},
        {"ids", QJsonArray::fromStringList(ids)},
        {"all", ids.isEmpty()},
    });
    QList<QJsonObject> out;
    for (const QJsonValue &v : result.toArray())
        if (v.isObject()) out.append(v.toObject());
    co_return out;
}

QCoro::Task<std::optional<qint64>> StremioAccount::libraryNewestChange()
{
    co_return Handoff::newestChange(co_await call("datastoreMeta", {{"authKey", requireAuth()}, {"collection", "libraryItem"}}));
}

QCoro::Task<void> StremioAccount::libraryPut(QList<QJsonObject> items)
{
    if (items.isEmpty()) co_return;
    QJsonArray changes;
    for (const QJsonObject &o : items) changes.append(o);
    co_await call("datastorePut", {{"authKey", requireAuth()}, {"collection", "libraryItem"}, {"changes", changes}});
}

QCoro::Task<void> StremioAccount::login(QString email, QString password)
{
    const QJsonValue result = co_await call("login", {{"type", "Login"}, {"email", email.trimmed()}, {"password", password}, {"facebook", false}});
    const QString authKey = Json::str(result.toObject()["authKey"]);
    if (authKey.isEmpty()) throw HttpError(200, Strings::get("stremio_no_session"));
    m_settings->update([&](Settings &s) {
        s.stremioAuthKey = authKey;
        s.stremioEmail = email.trimmed();
    });
    co_await syncAddons();
}

QCoro::Task<int> StremioAccount::syncAddons()
{
    const QJsonValue result = co_await call("addonCollectionGet", {{"type", "AddonCollectionGet"}, {"authKey", requireAuth()}, {"update", true}});
    QList<AddonEntry> remote;
    for (const QJsonValue &v : result.toObject()["addons"].toArray()) {
        const QJsonObject o = v.toObject();
        const QString url = Json::str(o["transportUrl"]);
        if (url.isEmpty() || !o["manifest"].isObject()) continue;
        const AddonEntry entry = AddonRepository::parseManifest(url, o["manifest"].toObject());
        const bool useful = std::any_of(entry.resources.begin(), entry.resources.end(), [](const AddonResource &r) {
            return r.name == QLatin1String("stream") || r.name == QLatin1String("subtitles");
        });
        if (useful) remote.append(entry);
    }
    m_settings->update([&](Settings &s) {
        QHash<QString, bool> enabledById;
        for (const AddonEntry &a : s.addons) enabledById.insert(a.id, a.enabled);
        QList<AddonEntry> merged;
        for (AddonEntry a : remote) {
            a.enabled = enabledById.value(a.id, true);
            merged.append(a);
        }
        for (const AddonEntry &l : s.addons)
            if (std::none_of(remote.begin(), remote.end(), [&](const AddonEntry &r) { return r.id == l.id; })) merged.append(l);
        s.addons = merged;
        s.addonsSeeded = true;
    });
    co_return int(remote.size());
}

void StremioAccount::logout()
{
    m_settings->update([](Settings &s) {
        s.stremioAuthKey = QString();
        s.stremioEmail = QString();
    });
}
