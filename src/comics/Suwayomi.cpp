#include "Suwayomi.h"

#include "App.h"
#include "Http.h"
#include "Reading.h"
#include "SuwayomiEngine.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QUrl>

QCoro::Task<void> Suwayomi::wake(QString serverId)
{
    if (serverId == QLatin1String(SuwayomiEngine::ServerId)) co_await App::instance().suwayomi()->ready();
}

QCoro::Task<QJsonObject> Suwayomi::graphql(QString serverId, QString query, QJsonObject variables)
{
    co_await wake(serverId);
    const auto server = App::instance().reading()->server(serverId);
    if (!server) throw HttpError(0, QStringLiteral("unknown server"));
    const QUrl url(server->url + "/api/graphql");
    QJsonObject body{{"query", query}};
    if (!variables.isEmpty()) body.insert("variables", variables);
    const QJsonDocument doc = co_await Http::instance().postJson(url, QJsonDocument(body), App::instance().reading()->authHeaders(serverId), 120'000);
    const QJsonArray errors = doc.object().value("errors").toArray();
    if (!errors.isEmpty()) throw HttpError(0, errors.first().toObject().value("message").toString());
    co_return doc.object().value("data").toObject();
}

QCoro::Task<Opds::Feed> Suwayomi::searchSource(QString serverId, QString sourceId, QString query, int page)
{
    page = std::max(1, page);
    // The source's id is a 64-bit number: GraphQL takes it as a string.
    const QJsonObject data = co_await graphql(serverId,
        QStringLiteral("mutation($q: String, $page: Int!) { fetchSourceManga(input: {source: \"%1\", type: SEARCH, page: $page, query: $q}) "
                       "{ hasNextPage mangas { id title thumbnailUrl } } }").arg(sourceId),
        QJsonObject{{"q", query}, {"page", page}});
    const auto server = App::instance().reading()->server(serverId);
    const QString base = server ? server->url : QString();
    const QJsonObject result = data.value("fetchSourceManga").toObject();
    Opds::Feed feed;
    feed.title = query;
    for (const QJsonValue &v : result.value("mangas").toArray()) {
        const QJsonObject m = v.toObject();
        const QString id = QString::number(m.value("id").toInt());
        Opds::Entry e;
        e.id = "urn:suwayomi:manga:" + id;
        e.title = m.value("title").toString();
        e.navigation = QUrl(base + "/api/opds/v1.2/series/" + id + "/chapters");
        const QString thumb = m.value("thumbnailUrl").toString();
        if (!thumb.isEmpty()) e.cover = QUrl(thumb.startsWith('/') ? base + thumb : thumb);
        feed.entries.append(e);
    }
    if (result.value("hasNextPage").toBool())
        feed.next = QUrl(QStringLiteral("suwayomi-search:/%1/%2?q=%3").arg(sourceId).arg(page + 1).arg(QString::fromLatin1(QUrl::toPercentEncoding(query))));
    co_return feed;
}
