#include "SourcesModel.h"

#include "App.h"
#include "Async.h"
#include "ComicImages.h"
#include "Http.h"
#include "Reading.h"
#include "Suwayomi.h"

#include <QCollator>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>

#include <algorithm>
#include <memory>

SourcesModel::SourcesModel(QObject *parent) : QObject(parent) {}

QVariantList SourcesModel::results() const
{
    QList<QVariantMap> list = m_results;
    // Sources with something found first, then the ones still looking, then the rest.
    auto rank = [](const QVariantMap &r) { return !r.value("series").toList().isEmpty() ? 0 : r.value("loading").toBool() ? 1 : 2; };
    std::stable_sort(list.begin(), list.end(), [&](const QVariantMap &a, const QVariantMap &b) { return rank(a) < rank(b); });
    QVariantList out;
    for (const QVariantMap &r : list) out.append(r);
    return out;
}

void SourcesModel::load(const QString &serverId)
{
    m_serverId = serverId;
    m_loading = true;
    m_error.clear();
    Q_EMIT changed();
    // One server, or every Suwayomi the user has ("").
    QStringList servers;
    for (const QVariant &v : App::instance().reading()->serversQml()) {
        const QVariantMap s = v.toMap();
        if (s.value("kind").toString() == QLatin1String("suwayomi") && (serverId.isEmpty() || s.value("id").toString() == serverId))
            servers.append(s.value("id").toString());
    }
    QPointer<SourcesModel> self(this);
    const int generation = ++m_loadGeneration;
    Async::launch([self, servers, generation]() -> QCoro::Task<void> {
        QList<QJsonObject> nodes;
        QString error;
        for (const QString &server : servers) {
            try {
                const QJsonObject data = co_await Suwayomi::graphql(server, QStringLiteral("query { sources { nodes { id name lang iconUrl } } }"));
                for (const QJsonValue &v : data.value("sources").toObject().value("nodes").toArray()) {
                    QJsonObject s = v.toObject();
                    // The Local source is Suwayomi's own folder: Pierr's library already reads folders.
                    if (s.value("id").toVariant().toString() == QLatin1String("0")) continue;
                    s.insert("server", server);
                    nodes.append(s);
                }
            } catch (const HttpError &e) {
                error = e.code == 401 || e.code == 403 ? QStringLiteral("auth") : e.text;
            }
            if (!self || self->m_loadGeneration != generation) co_return;
        }
        self->m_loading = false;
        self->m_error = nodes.isEmpty() ? error : QString();
        self->m_sources.clear();
        QCollator collator;
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(nodes.begin(), nodes.end(), [&](const QJsonObject &a, const QJsonObject &b) { return collator.compare(a.value("name").toString(), b.value("name").toString()) < 0; });
        for (const QJsonObject &s : nodes) {
            const QString server = s.value("server").toString();
            const auto info = App::instance().reading()->server(server);
            const QString base = info ? info->url : QString();
            const QString id = s.value("id").toVariant().toString();
            const QString icon = s.value("iconUrl").toString();
            self->m_sources.append(QVariantMap{
                {"id", id}, {"server", server}, {"name", s.value("name")}, {"lang", s.value("lang")},
                {"icon", icon.isEmpty() ? QString() : ComicImages::remoteUrl(server, icon.startsWith('/') ? base + icon : icon)},
                {"catalog", base + "/api/opds/v1.2/explore/source/" + id}});
        }
        Q_EMIT self->changed();
    });
}

void SourcesModel::clearSearch()
{
    ++m_generation;
    m_query.clear();
    m_results.clear();
    Q_EMIT changed();
}

void SourcesModel::search(const QString &text)
{
    const QString query = text.trimmed();
    if (query.isEmpty()) return clearSearch();
    const int generation = ++m_generation;
    m_query = query;
    m_results.clear();
    for (const QVariant &v : m_sources) {
        const QVariantMap s = v.toMap();
        m_results.append({{"id", s.value("id")}, {"server", s.value("server")}, {"name", s.value("name")}, {"icon", s.value("icon")}, {"loading", true}, {"series", QVariantList{}}});
    }
    Q_EMIT changed();
    // Four sources at a time: each one goes out to its site through the server.
    auto next = std::make_shared<int>(0);
    QPointer<SourcesModel> self(this);
    const int count = int(m_results.size());
    for (int worker = 0; worker < std::min(4, count); ++worker) {
        Async::launch([self, query, generation, next, count]() -> QCoro::Task<void> {
            while (self && self->m_generation == generation && *next < count) {
                const int i = (*next)++;
                const QString sourceId = self->m_results[i].value("id").toString();
                const QString serverId = self->m_results[i].value("server").toString();
                QVariantList series;
                QString error;
                try {
                    const Opds::Feed feed = co_await Suwayomi::searchSource(serverId, sourceId, query, 1);
                    for (const Opds::Entry &e : feed.entries)
                        series.append(QVariantMap{{"title", e.title}, {"cover", ComicImages::remoteUrl(serverId, e.cover.toString())},
                                                  {"navigation", e.navigation.toString()}});
                } catch (const HttpError &e) {
                    error = e.text;
                }
                if (!self || self->m_generation != generation) co_return;
                QVariantMap &r = self->m_results[i];
                r.insert("loading", false);
                r.insert("series", series);
                r.insert("error", error);
                Q_EMIT self->changed();
            }
        });
    }
}
