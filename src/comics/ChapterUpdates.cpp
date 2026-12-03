#include "ChapterUpdates.h"

#include "App.h"
#include "Http.h"
#include "Opds.h"
#include "Remote.h"
#include "Suwayomi.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QUrl>

QCoro::Task<std::optional<QStringList>> ChapterUpdates::chapters(FollowedSeries series)
{
    const auto server = App::instance().reading()->server(series.serverId);
    if (!server) co_return std::nullopt;
    QStringList ids;
    try {
        co_await Suwayomi::wake(series.serverId);
        // Suwayomi: the source's site is asked again (its OPDS feed only lists what it has stored).
        static const QRegularExpression manga(QStringLiteral("/series/(\\d+)/chapters"));
        const auto m = manga.match(series.url);
        if (server->kind == QLatin1String("suwayomi") && m.hasMatch()) {
            const QJsonObject data = co_await Suwayomi::graphql(series.serverId,
                "mutation($id: Int!) { fetchChapters(input: {mangaId: $id}) { chapters { id } } }", QJsonObject{{"id", m.captured(1).toInt()}});
            for (const QJsonValue &c : data.value("fetchChapters").toObject().value("chapters").toArray())
                ids.append("suwayomi:" + QString::number(c.toObject().value("id").toInt()));
            co_return ids;
        }
        const auto auth = App::instance().reading()->authHeaders(series.serverId);
        QUrl url(series.url);
        for (int page = 0; page < 50 && !url.isEmpty(); ++page) {
            const Opds::Feed feed = Opds::parse(co_await Remote::get(url, auth, 60'000), url);
            if (!feed.error.isEmpty()) co_return std::nullopt;
            for (const Opds::Entry &e : feed.entries)
                if (e.isBook()) ids.append(e.id.isEmpty() ? e.title : e.id);
            url = feed.next;
        }
    } catch (const HttpError &) {
        co_return std::nullopt;
    }
    co_return ids;
}
