#include "TmdbApi.h"

#include "Http.h"
#include "Json.h"
#include "Settings.h"
#include "Strings.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QUrlQuery>

#include <algorithm>

namespace {
/** Talk shows, news, reality and documentaries: appearances, not roles. */
const QSet<int> kNotRoles = {10767, 10763, 10764, 99};

bool isSelf(const QString &character)
{
    static const QRegularExpression self(QStringLiteral("^(self|himself|herself|themselves).*"), QRegularExpression::CaseInsensitiveOption);
    return self.match(character.trimmed()).hasMatch();
}

QString nonBlank(const QString &s) { return s.trimmed().isEmpty() ? QString() : s; }

QList<int> ints(const QJsonValue &v)
{
    QList<int> out;
    for (const QJsonValue &x : v.toArray()) out.append(x.toInt());
    return out;
}
}

QCoro::Task<QJsonObject> TmdbApi::get(QString path, Params params)
{
    const Settings &s = m_settings->current();
    const QString key = s.tmdbKey;
    const bool bearer = key.startsWith(QLatin1String("eyJ"));
    QUrl url(QStringLiteral("https://api.themoviedb.org/3/") + path);
    QUrlQuery query;
    if (std::none_of(params.begin(), params.end(), [](const auto &p) { return p.first == QLatin1String("language"); }))
        query.addQueryItem("language", s.language);
    for (const auto &[k, v] : params)
        if (!v.isNull()) query.addQueryItem(k, QString::fromLatin1(QUrl::toPercentEncoding(v)));
    if (!bearer) query.addQueryItem("api_key", key);
    url.setQuery(query);
    Headers headers;
    if (bearer) headers.append({"Authorization", "Bearer " + key.toUtf8()});
    QJsonDocument doc;
    try {
        doc = co_await Http::instance().getJson(url, headers);
    } catch (const HttpError &e) {
        if (e.code > 0) throw HttpError(e.code, Strings::get("meta_error_tmdb", {e.code}));
        throw;
    }
    co_return doc.object();
}

QString TmdbApi::imageLanguages() const
{
    const QString lang = m_settings->current().language.section('-', 0, 0);
    return lang == QLatin1String("en") ? QStringLiteral("en,null") : lang + ",en,null";
}

QString TmdbApi::bestLogo(const QJsonObject &images) const
{
    const QString lang = m_settings->current().language.section('-', 0, 0);
    QJsonArray logos = images["logos"].toArray();
    QList<QJsonObject> list;
    for (const QJsonValue &v : logos) list.append(v.toObject());
    auto rank = [&](const QJsonObject &o) {
        const QJsonValue l = o["iso_639_1"];
        if (l.isString() && l.toString() == lang) return 0;
        if (l.isString() && l.toString() == QLatin1String("en")) return 1;
        if (l.isNull() || l.isUndefined()) return 2;
        return 3;
    };
    std::stable_sort(list.begin(), list.end(), [&](const QJsonObject &a, const QJsonObject &b) {
        if (rank(a) != rank(b)) return rank(a) < rank(b);
        return a["vote_average"].toDouble() > b["vote_average"].toDouble();
    });
    return list.isEmpty() ? QString() : Json::str(list.first()["file_path"]);
}

std::optional<MediaItem> TmdbApi::toMediaItem(const QJsonObject &o, std::optional<Media::Type> forced)
{
    const auto type = forced ? forced : Media::fromTmdb(Json::str(o["media_type"]));
    if (!type || o["adult"].toBool()) return std::nullopt;
    const QString title = o.contains("title") ? Json::str(o["title"]) : Json::str(o["name"]);
    if (title.isNull()) return std::nullopt;
    MediaItem item;
    item.id = o["id"].toInt();
    item.type = *type;
    item.title = title;
    item.posterPath = Json::str(o["poster_path"]);
    item.backdropPath = Json::str(o["backdrop_path"]);
    item.overview = Json::str(o["overview"], QStringLiteral(""));
    const QString date = o.contains("release_date") ? Json::str(o["release_date"]) : Json::str(o["first_air_date"]);
    if (!date.left(4).trimmed().isEmpty()) item.year = date.left(4);
    item.rating = o["vote_average"].toDouble();
    item.genreIds = ints(o["genre_ids"]);
    return item;
}

static QList<MediaItem> results(const QJsonObject &page, std::optional<Media::Type> forced)
{
    QList<MediaItem> out;
    for (const QJsonValue &v : page["results"].toArray())
        if (auto item = TmdbApi::toMediaItem(v.toObject(), forced)) out.append(*item);
    return out;
}

QCoro::Task<QList<MediaItem>> TmdbApi::trending(QString type, int page)
{
    co_return results(co_await get("trending/" + type + "/week", {{"page", QString::number(page)}}), std::nullopt);
}

QCoro::Task<QList<MediaItem>> TmdbApi::list(Media::Type type, QString path, int page)
{
    co_return results(co_await get(Media::tmdb(type) + "/" + path, {{"page", QString::number(page)}, {"region", m_settings->current().region}}), type);
}

QCoro::Task<QList<MediaItem>> TmdbApi::discover(Media::Type type, Params params)
{
    co_return results(co_await get("discover/" + Media::tmdb(type), params), type);
}

QCoro::Task<QList<MediaItem>> TmdbApi::search(QString query, int page)
{
    co_return results(co_await get("search/multi", {{"query", query}, {"page", QString::number(page)}, {"include_adult", "false"}}), std::nullopt);
}

QCoro::Task<QString> TmdbApi::logo(Media::Type type, int id)
{
    co_return bestLogo(co_await get(Media::tmdb(type) + "/" + QString::number(id) + "/images", {{"include_image_language", imageLanguages()}}));
}

QCoro::Task<QMap<int, QString>> TmdbApi::genreNames()
{
    const QString lang = m_settings->current().language;
    if (!m_genres.isEmpty() && m_genresLanguage == lang) co_return m_genres;
    const QJsonObject movie = co_await get("genre/movie/list");
    const QJsonObject tv = co_await get("genre/tv/list");
    QMap<int, QString> out;
    for (const QJsonObject &list : {movie, tv})
        for (const QJsonValue &g : list["genres"].toArray()) out.insert(g["id"].toInt(), Json::str(g["name"]));
    m_genres = out;
    m_genresLanguage = lang;
    co_return out;
}

QCoro::Task<Details> TmdbApi::details(Media::Type type, int id)
{
    const QString cacheKey = Media::tmdb(type) + ":" + QString::number(id) + ":" + m_settings->current().language;
    if (auto it = m_details.constFind(cacheKey); it != m_details.constEnd()) co_return *it;
    const QString append = type == Media::Type::Movie
        ? QStringLiteral("credits,images,recommendations,external_ids,release_dates,watch/providers")
        : QStringLiteral("credits,images,recommendations,external_ids,content_ratings,watch/providers");
    const QJsonObject d = co_await get(Media::tmdb(type) + "/" + QString::number(id), {{"append_to_response", append}, {"include_image_language", imageLanguages()}});
    const QString region = m_settings->current().region;

    QString certification;
    if (type == Media::Type::Movie) {
        const QJsonArray byCountry = d["release_dates"].toObject()["results"].toArray();
        QJsonObject chosen;
        for (const QJsonValue &c : byCountry) if (Json::str(c["iso_3166_1"]) == region) { chosen = c.toObject(); break; }
        if (chosen.isEmpty()) for (const QJsonValue &c : byCountry) if (Json::str(c["iso_3166_1"]) == QLatin1String("US")) { chosen = c.toObject(); break; }
        for (const QJsonValue &date : chosen["release_dates"].toArray()) {
            const QString cert = nonBlank(Json::str(date["certification"]));
            if (!cert.isNull()) { certification = cert; break; }
        }
    } else {
        const QJsonArray ratings = d["content_ratings"].toObject()["results"].toArray();
        QJsonObject chosen;
        for (const QJsonValue &c : ratings) if (Json::str(c["iso_3166_1"]) == region) { chosen = c.toObject(); break; }
        if (chosen.isEmpty()) for (const QJsonValue &c : ratings) if (Json::str(c["iso_3166_1"]) == QLatin1String("US")) { chosen = c.toObject(); break; }
        certification = nonBlank(Json::str(chosen["rating"]));
    }

    MediaItem item;
    item.id = d["id"].toInt();
    item.type = type;
    item.title = !Json::str(d["title"]).isNull() ? Json::str(d["title"]) : Json::str(d["name"], QStringLiteral(""));
    item.posterPath = Json::str(d["poster_path"]);
    item.backdropPath = Json::str(d["backdrop_path"]);
    item.overview = Json::str(d["overview"], QStringLiteral(""));
    const QString date = !Json::str(d["release_date"]).isNull() ? Json::str(d["release_date"]) : Json::str(d["first_air_date"]);
    if (!date.left(4).trimmed().isEmpty()) item.year = date.left(4);
    item.rating = d["vote_average"].toDouble();
    for (const QJsonValue &g : d["genres"].toArray()) item.genreIds.append(g["id"].toInt());

    Details out;
    out.item = item;
    out.tagline = nonBlank(Json::str(d["tagline"]));
    for (const QJsonValue &g : d["genres"].toArray()) out.genres.append(Json::str(g["name"]));
    if (d["runtime"].isDouble()) out.runtime = d["runtime"].toInt();
    else if (!d["episode_run_time"].toArray().isEmpty()) out.runtime = d["episode_run_time"].toArray().first().toInt();
    for (const QJsonValue &s : d["seasons"].toArray()) {
        const int n = s["season_number"].toInt();
        const int count = s["episode_count"].toInt();
        if (n <= 0 || count <= 0) continue;
        const QString name = Json::str(s["name"]);
        out.seasons.append({n, name.isNull() ? Strings::get("common_season_n", {n}) : name, count});
    }
    const QJsonArray cast = d["credits"].toObject()["cast"].toArray();
    for (int i = 0; i < cast.size() && i < 20; ++i) {
        const QJsonObject c = cast[i].toObject();
        CastMember member;
        member.id = c["id"].toInt();
        member.name = Json::str(c["name"]);
        member.character = Json::str(c["character"]);
        member.profilePath = Json::str(c["profile_path"]);
        member.personId = c["id"].toInt();
        out.cast.append(member);
    }
    for (const MediaItem &r : results(d["recommendations"].toObject(), type))
        if (!r.posterPath.isEmpty()) out.recommendations.append(r);
    out.imdbId = !Json::str(d["imdb_id"]).isNull() ? Json::str(d["imdb_id"]) : Json::str(d["external_ids"].toObject()["imdb_id"]);
    out.logoPath = bestLogo(d["images"].toObject());
    out.status = Json::str(d["status"]);
    out.certification = certification;
    if (d["belongs_to_collection"].isObject()) out.collectionId = d["belongs_to_collection"].toObject()["id"].toInt();

    const QJsonObject providers = d["watch/providers"].toObject()["results"].toObject()[region].toObject();
    if (!providers.isEmpty()) {
        auto mapped = [](QJsonArray list) {
            QList<QJsonObject> items;
            for (const QJsonValue &v : list) items.append(v.toObject());
            std::stable_sort(items.begin(), items.end(), [](const QJsonObject &a, const QJsonObject &b) { return a["display_priority"].toInt() < b["display_priority"].toInt(); });
            QList<WatchProvider> out;
            QSet<int> seen;
            for (const QJsonObject &p : items) {
                const int pid = p["provider_id"].toInt();
                if (seen.contains(pid)) continue;
                seen.insert(pid);
                out.append({pid, Json::str(p["provider_name"]), Json::str(p["logo_path"])});
            }
            return out;
        };
        WatchProviders wp;
        wp.link = Json::str(providers["link"]);
        wp.stream = mapped(providers["flatrate"].toArray());
        QJsonArray free = providers["free"].toArray();
        for (const QJsonValue &v : providers["ads"].toArray()) free.append(v);
        wp.free = mapped(free);
        wp.rent = mapped(providers["rent"].toArray());
        wp.buy = mapped(providers["buy"].toArray());
        out.providers = wp;
    }
    m_details.insert(cacheKey, out);
    co_return out;
}

QCoro::Task<std::optional<Saga>> TmdbApi::collection(int id)
{
    const QJsonObject c = co_await get("collection/" + QString::number(id));
    QList<QJsonObject> parts;
    for (const QJsonValue &v : c["parts"].toArray()) parts.append(v.toObject());
    std::stable_sort(parts.begin(), parts.end(), [](const QJsonObject &a, const QJsonObject &b) {
        const QString da = Json::str(a["release_date"]).trimmed(), db = Json::str(b["release_date"]).trimmed();
        if (da.isEmpty() != db.isEmpty()) return !da.isEmpty();
        return da < db;
    });
    Saga saga;
    saga.name = Json::str(c["name"]);
    for (const QJsonObject &p : parts)
        if (auto item = toMediaItem(p, Media::Type::Movie)) saga.parts.append(*item);
    if (saga.parts.size() < 2 || saga.name.isNull()) co_return std::nullopt;
    co_return saga;
}

QCoro::Task<Person> TmdbApi::person(int id)
{
    const QJsonObject p = co_await get("person/" + QString::number(id), {{"append_to_response", "combined_credits"}});
    QString bio = nonBlank(Json::str(p["biography"]));
    // Many biographies exist only in English.
    if (bio.isNull() && !m_settings->current().language.startsWith(QLatin1String("en"))) {
        try {
            const QJsonObject en = co_await get("person/" + QString::number(id), {{"language", "en-US"}});
            bio = nonBlank(Json::str(en["biography"]));
        } catch (...) {
        }
    }
    const QString department = Json::str(p["known_for_department"]);
    const bool directing = department == QLatin1String("Directing");
    QList<QJsonObject> credits;
    for (const QJsonValue &c : p["combined_credits"].toObject()["cast"].toArray()) {
        const QString character = Json::str(c["character"]);
        if (character.isNull() || !isSelf(character)) credits.append(c.toObject());
    }
    if (directing)
        for (const QJsonValue &c : p["combined_credits"].toObject()["crew"].toArray())
            if (Json::str(c["job"]) == QLatin1String("Director")) credits.append(c.toObject());
    QList<QJsonObject> titles;
    QSet<QString> seen;
    for (const QJsonObject &c : credits) {
        if (Json::str(c["poster_path"]).isNull()) continue;
        const QList<int> genres = ints(c["genre_ids"]);
        if (std::any_of(genres.begin(), genres.end(), [](int g) { return kNotRoles.contains(g); })) continue;
        const QString key = Json::str(c["media_type"]) + ":" + QString::number(c["id"].toInt());
        if (seen.contains(key)) continue;
        seen.insert(key);
        titles.append(c);
    }
    QList<QJsonObject> byVotes = titles;
    std::stable_sort(byVotes.begin(), byVotes.end(), [](const QJsonObject &a, const QJsonObject &b) { return a["vote_count"].toInt() > b["vote_count"].toInt(); });
    QList<QJsonObject> byDate = titles;
    auto dateOf = [](const QJsonObject &o) {
        const QString d = Json::str(o["release_date"]).trimmed();
        return d.isEmpty() ? Json::str(o["first_air_date"]).trimmed() : d;
    };
    // Newest first, undated ones last.
    std::stable_sort(byDate.begin(), byDate.end(), [&](const QJsonObject &a, const QJsonObject &b) {
        const QString da = dateOf(a), db = dateOf(b);
        if (da.isEmpty() != db.isEmpty()) return !da.isEmpty();
        return da > db;
    });
    Person person;
    person.name = Json::str(p["name"]);
    person.profilePath = Json::str(p["profile_path"]);
    person.biography = bio;
    person.department = department;
    person.birthday = nonBlank(Json::str(p["birthday"]));
    person.deathday = nonBlank(Json::str(p["deathday"]));
    person.birthplace = nonBlank(Json::str(p["place_of_birth"]));
    for (int i = 0; i < byVotes.size() && person.knownFor.size() < 12; ++i)
        if (auto item = toMediaItem(byVotes[i], std::nullopt)) person.knownFor.append(*item);
    for (const QJsonObject &c : byDate)
        if (auto item = toMediaItem(c, std::nullopt)) person.credits.append(*item);
    co_return person;
}

QCoro::Task<QList<Episode>> TmdbApi::season(int tvId, int number)
{
    const QString cacheKey = QString::number(tvId) + ":" + QString::number(number) + ":" + m_settings->current().language;
    if (auto it = m_seasons.constFind(cacheKey); it != m_seasons.constEnd()) co_return *it;
    const QJsonObject season = co_await get("tv/" + QString::number(tvId) + "/season/" + QString::number(number));
    QList<Episode> out;
    for (const QJsonValue &v : season["episodes"].toArray()) {
        const QJsonObject e = v.toObject();
        Episode ep;
        ep.season = e["season_number"].toInt();
        ep.number = e["episode_number"].toInt();
        const QString name = nonBlank(Json::str(e["name"]));
        ep.name = name.isNull() ? Strings::get("common_episode_n", {ep.number}) : name;
        ep.overview = Json::str(e["overview"], QStringLiteral(""));
        ep.stillPath = Json::str(e["still_path"]);
        if (e["runtime"].isDouble()) ep.runtime = e["runtime"].toInt();
        ep.airDate = Json::str(e["air_date"]);
        out.append(ep);
    }
    m_seasons.insert(cacheKey, out);
    co_return out;
}
