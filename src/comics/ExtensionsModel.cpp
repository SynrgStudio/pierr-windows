#include "ExtensionsModel.h"

#include "App.h"
#include "Async.h"
#include "ComicImages.h"
#include "ExtensionStores.h"
#include "Http.h"
#include "Reading.h"
#include "Strings.h"
#include "Suwayomi.h"

#include <QCollator>
#include <QHash>
#include <QJsonObject>
#include <QPointer>

#include <algorithm>

namespace {
const QString kFields = QStringLiteral("pkgName name lang versionName iconUrl isInstalled hasUpdate isObsolete isNsfw");
const QString kStoreFields = QStringLiteral("name indexUrl badgeLabel");
// What the server already knows: no store is asked (fast).
const QString kLocal = QStringLiteral("query { extensions { nodes { %1 } } extensionStores { nodes { %2 } } }");
// The stores asked again for what they offer (slow: one request per store).
const QString kFetch = QStringLiteral("mutation { fetchExtensions(input: {}) { extensions { %1 } extensionStores { %2 } } }");
}

ExtensionsModel::ExtensionsModel(QObject *parent) : QObject(parent) {}

void ExtensionsModel::setFilter(const QString &filter)
{
    if (filter == m_filter) return;
    m_filter = filter;
    Q_EMIT changed();
}

void ExtensionsModel::setLanguage(const QString &language)
{
    m_languageChosen = true;
    if (language == m_language) return;
    m_language = language;
    Q_EMIT changed();
}

int ExtensionsModel::installedCount() const
{
    return int(std::count_if(m_extensions.begin(), m_extensions.end(), [](const QJsonValue &v) { return v.toObject().value("isInstalled").toBool(); }));
}

QVariantList ExtensionsModel::languages() const
{
    QHash<QString, int> counts;
    for (const QJsonValue &v : m_extensions)
        if (m_showNsfw || !v.toObject().value("isNsfw").toBool()) ++counts[v.toObject().value("lang").toString()];
    QList<QPair<QString, int>> list;
    for (auto it = counts.begin(); it != counts.end(); ++it) list.append({it.key(), it.value()});
    std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
    QVariantList out;
    for (const auto &[code, count] : list) out.append(QVariantMap{{"code", code}, {"count", count}});
    return out;
}

QVariantList ExtensionsModel::extensions() const
{
    const QString filter = m_filter.trimmed();
    QList<QJsonObject> list;
    for (const QJsonValue &v : m_extensions) {
        const QJsonObject e = v.toObject();
        if (m_language == QLatin1String("installed") ? !e.value("isInstalled").toBool()
                                                    : !m_language.isEmpty() && e.value("lang").toString() != m_language)
            continue;
        if (!filter.isEmpty() && !e.value("name").toString().contains(filter, Qt::CaseInsensitive)) continue;
        // Installed ones always show, whatever they are.
        if (!m_showNsfw && e.value("isNsfw").toBool() && !e.value("isInstalled").toBool()) continue;
        list.append(e);
    }
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(list.begin(), list.end(), [&](const QJsonObject &a, const QJsonObject &b) {
        if (a.value("isInstalled").toBool() != b.value("isInstalled").toBool()) return a.value("isInstalled").toBool();
        return collator.compare(a.value("name").toString(), b.value("name").toString()) < 0;
    });
    const auto server = App::instance().reading()->server(m_serverId);
    QVariantList out;
    for (const QJsonObject &e : list) {
        const QString icon = e.value("iconUrl").toString();
        out.append(QVariantMap{{"pkgName", e.value("pkgName")}, {"name", e.value("name")}, {"lang", e.value("lang")},
                               {"version", e.value("versionName")}, {"installed", e.value("isInstalled")},
                               {"hasUpdate", e.value("hasUpdate")}, {"obsolete", e.value("isObsolete")}, {"nsfw", e.value("isNsfw")},
                               {"icon", server && !icon.isEmpty() ? ComicImages::remoteUrl(m_serverId, icon.startsWith('/') ? server->url + icon : icon) : QString()}});
    }
    return out;
}

void ExtensionsModel::load(const QString &serverId)
{
    m_serverId = serverId;
    reloadLocal();
}

void ExtensionsModel::reloadLocal() { run(kLocal.arg(kFields, kStoreFields), {}, {}, false); }

void ExtensionsModel::refresh() { run(kFetch.arg(kFields, kStoreFields), {}, {}, false); }

void ExtensionsModel::addStore(const QString &text)
{
    const QStringList urls = ExtensionStores::indexUrls(text);
    if (urls.isEmpty()) return;
    // Added one by one, then every store is asked again so their extensions show.
    QPointer<ExtensionsModel> self(this);
    const QString serverId = m_serverId;
    m_loading = true;
    m_error.clear();
    Q_EMIT changed();
    Async::launch([self, serverId, urls]() -> QCoro::Task<void> {
        QStringList failed;
        for (const QString &url : urls) {
            try {
                co_await Suwayomi::graphql(serverId, QStringLiteral("mutation($url: String!) { addExtensionStore(input: {indexUrl: $url}) { extensionStore { name } } }"),
                                           QJsonObject{{"url", url}});
            } catch (const HttpError &e) {
                failed.append(url + ": " + e.text);
            }
            if (!self) co_return;
        }
        if (!self) co_return;
        self->refresh();
        // refresh() clears the error: the failed ones stay on screen.
        if (!failed.isEmpty()) {
            self->m_error = failed.join('\n');
            Q_EMIT self->changed();
        }
    });
}

void ExtensionsModel::removeStore(const QString &indexUrl)
{
    // [indexUrl] is the address the server keeps it under (it matches on that one).
    run(QStringLiteral("mutation($url: String!) { removeExtensionStore(input: {indexUrl: $url}) { clientMutationId } }"), {{"url", indexUrl}}, QStringLiteral("store"), true);
}

void ExtensionsModel::install(const QString &pkgName)
{
    run(QStringLiteral("mutation($id: String!) { updateExtension(input: {id: $id, patch: {install: true}}) { extension { pkgName } } }"),
        {{"id", pkgName}}, pkgName, true);
}

void ExtensionsModel::update(const QString &pkgName)
{
    run(QStringLiteral("mutation($id: String!) { updateExtension(input: {id: $id, patch: {update: true}}) { extension { pkgName } } }"),
        {{"id", pkgName}}, pkgName, true);
}

void ExtensionsModel::uninstall(const QString &pkgName)
{
    run(QStringLiteral("mutation($id: String!) { updateExtension(input: {id: $id, patch: {uninstall: true}}) { extension { pkgName } } }"),
        {{"id", pkgName}}, pkgName, true);
}

void ExtensionsModel::run(const QString &query, const QJsonObject &variables, const QString &busy, bool thenLocal)
{
    if (m_serverId.isEmpty()) return;
    m_loading = busy.isEmpty();
    m_busy = busy;
    m_error.clear();
    Q_EMIT changed();
    QPointer<ExtensionsModel> self(this);
    const QString serverId = m_serverId;
    Async::launch([self, serverId, query, variables, thenLocal]() -> QCoro::Task<void> {
        QJsonObject data;
        QString error;
        try {
            data = co_await Suwayomi::graphql(serverId, query, variables);
        } catch (const HttpError &e) {
            error = e.code == 401 || e.code == 403 ? QStringLiteral("auth") : e.text;
        }
        if (!self) co_return;
        self->m_busy.clear();
        if (!error.isEmpty()) {
            self->m_loading = false;
            self->m_error = error;
            Q_EMIT self->changed();
            co_return;
        }
        // After installing, removing or dropping a store: the list again, from the server (fast).
        if (thenLocal) {
            self->reloadLocal();
            co_return;
        }
        self->take(data);
        // The first time: nothing known yet, so the stores are asked.
        if (self->m_extensions.isEmpty() && !self->m_stores.isEmpty() && query.startsWith(QLatin1String("query"))) self->refresh();
    });
}

void ExtensionsModel::take(const QJsonObject &data)
{
    m_loading = false;
    // Either shape: the query's (nodes) or fetchExtensions' (lists).
    const QJsonObject fetched = data.value("fetchExtensions").toObject();
    const bool isFetch = !fetched.isEmpty();
    m_extensions = isFetch ? fetched.value("extensions").toArray() : data.value("extensions").toObject().value("nodes").toArray();
    const QJsonArray stores = isFetch ? fetched.value("extensionStores").toArray() : data.value("extensionStores").toObject().value("nodes").toArray();
    m_stores.clear();
    for (const QJsonValue &v : stores) {
        const QJsonObject s = v.toObject();
        m_stores.append(QVariantMap{{"name", s.value("name")}, {"indexUrl", s.value("indexUrl")}, {"badge", s.value("badgeLabel")}});
    }
    // Opens on the app's language when there are extensions in it (and none was picked).
    if (!m_languageChosen) {
        const QString own = Strings::instance().language();
        const bool has = std::any_of(m_extensions.begin(), m_extensions.end(), [&](const QJsonValue &v) { return v.toObject().value("lang").toString() == own; });
        m_language = installedCount() > 0 ? QStringLiteral("installed") : has ? own : QString();
    }
    Q_EMIT changed();
}
