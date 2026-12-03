#include "TmdbAddon.h"

#include "Async.h"
#include "Http.h"
#include "Json.h"
#include "Settings.h"
#include "Strings.h"

#include <QJsonArray>
#include <QMap>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace {
const QString kBase = QStringLiteral("https://tmdb.elfhosted.com/");
const QString kCinemeta = QStringLiteral("https://v3-cinemeta.strem.io/");
/** Genre names (as the addon spells them in each language) of shows people appear in as themselves. */
const QSet<QString> kAppearanceGenres = {"Talk", "News", "Noticias", "Notícias", "Reality", "Documentary", "Documental", "Documentário"};

std::optional<int> optInt(const QJsonValue &v)
{
    if (v.isDouble()) return v.toInt();
    if (v.isString()) {
        bool ok = false;
        const int n = v.toString().toInt(&ok);
        if (ok) return n;
    }
    return std::nullopt;
}

QString nonBlank(const QString &s) { return s.trimmed().isEmpty() ? QString() : s; }
}

AddonMeta AddonMeta::fromJson(const QJsonObject &o)
{
    AddonMeta m;
    m.id = Json::str(o["id"]);
    m.name = Json::str(o["name"]);
    m.poster = Json::str(o["poster"]);
    m.background = Json::str(o["background"]);
    m.logo = Json::str(o["logo"]);
    m.description = Json::str(o["description"]);
    m.releaseInfo = Json::str(o["releaseInfo"]);
    m.year = Json::str(o["year"]);
    m.imdbRating = Json::str(o["imdbRating"]);
    m.runtime = Json::str(o["runtime"]);
    m.status = Json::str(o["status"]);
    m.ageRating = Json::str(o["ageRating"]);
    m.imdbId = Json::str(o["imdb_id"]);
    m.genres = o.contains("genres") ? Json::strings(o["genres"]) : Json::strings(o["genre"]);
    for (const QJsonValue &v : o["videos"].toArray()) {
        const QJsonObject j = v.toObject();
        AddonVideo video;
        video.id = Json::str(j["id"]);
        video.name = Json::str(j["name"]);
        video.title = Json::str(j["title"]);
        video.thumbnail = Json::str(j["thumbnail"]);
        video.overview = Json::str(j["overview"]);
        video.description = Json::str(j["description"]);
        video.runtime = Json::str(j["runtime"]);
        video.released = Json::str(j["released"]);
        video.firstAired = Json::str(j["firstAired"]);
        video.season = optInt(j["season"]);
        video.episode = optInt(j["episode"]);
        video.number = optInt(j["number"]);
        m.videos.append(video);
    }
    for (const QJsonValue &v : o["app_extras"].toObject()["cast"].toArray()) {
        const QJsonObject j = v.toObject();
        m.cast.append({Json::str(j["name"]), Json::str(j["character"]), Json::str(j["photo"])});
    }
    return m;
}

std::optional<MediaItem> AddonMeta::toMediaItem(Media::Type type) const
{
    bool ok = false;
    const int tmdbId = QString(id).remove(QStringLiteral("tmdb:")).toInt(&ok);
    if (!ok || nonBlank(name).isNull()) return std::nullopt;
    MediaItem item;
    item.id = tmdbId;
    item.type = type;
    item.title = name;
    item.posterPath = TmdbAddon::tmdbPath(poster);
    item.backdropPath = TmdbAddon::tmdbPath(background);
    item.overview = description.isNull() ? QStringLiteral("") : description;
    const QString y = (releaseInfo.isEmpty() ? year : releaseInfo).left(4);
    if (!y.trimmed().isEmpty()) item.year = y;
    item.rating = imdbRating.toDouble();
    item.genres = genres;
    if (imdbId.startsWith(QLatin1String("tt"))) item.imdbId = imdbId;
    return item;
}

std::optional<MediaItem> AddonMeta::toQuickItem(Media::Type type) const
{
    if (!id.startsWith(QLatin1String("tt")) || nonBlank(name).isNull()) return std::nullopt;
    MediaItem item;
    item.type = type;
    item.title = name;
    // Cinemeta's list gives the small poster; the same host has a sharper one.
    if (!poster.isEmpty()) item.posterPath = QString(poster).replace(QStringLiteral("/poster/small/"), QStringLiteral("/poster/medium/"));
    if (!background.isEmpty()) item.backdropPath = background;
    const QString y = (releaseInfo.isEmpty() ? year : releaseInfo).left(4);
    if (!y.trimmed().isEmpty()) item.year = y;
    item.imdbId = id;
    return item;
}

QList<Episode> AddonMeta::episodes() const
{
    QList<Episode> out;
    for (const AddonVideo &v : videos) {
        if (!v.season) continue;
        const auto number = v.episode ? v.episode : v.number;
        if (!number) continue;
        Episode e;
        e.season = *v.season;
        e.number = *number;
        e.name = !nonBlank(v.name).isNull() ? v.name : !nonBlank(v.title).isNull() ? v.title : Strings::get("common_episode_n", {*number});
        e.overview = !v.overview.isNull() ? v.overview : !v.description.isNull() ? v.description : QStringLiteral("");
        e.stillPath = TmdbAddon::tmdbPath(v.thumbnail);
        e.runtime = TmdbAddon::parseRuntime(v.runtime);
        const QString date = (v.released.isEmpty() ? v.firstAired : v.released).left(10);
        if (!date.isEmpty()) e.airDate = date;
        out.append(e);
    }
    return out;
}

QString TmdbAddon::tmdbPath(const QString &url)
{
    // The addon writes "…/w500null" for titles without an image.
    if (url.trimmed().isEmpty() || url.endsWith(QLatin1String("null"))) return {};
    static const QRegularExpression tmdbImage(QStringLiteral(R"(^https?://image\.tmdb\.org/t/p/[^/]+(/.+)$)"));
    const auto m = tmdbImage.match(url);
    return m.hasMatch() ? m.captured(1) : url;
}

QVariant TmdbAddon::parseRuntime(const QString &text)
{
    static const QRegularExpression runtime(QStringLiteral(R"(^(?:(\d+)\s*h)?\s*(?:(\d+)\s*min)?$)"));
    const auto m = runtime.match(text.trimmed());
    if (text.trimmed().isEmpty() || !m.hasMatch()) return {};
    const int minutes = m.captured(1).toInt() * 60 + m.captured(2).toInt();
    return minutes > 0 ? QVariant(minutes) : QVariant();
}

QString TmdbAddon::escape(const QString &value)
{
    // Like Java's URLEncoder (what Stremio does), with spaces as %20: a raw "&" (as in
    // "Sci-Fi & Fantasy") would cut the value in two.
    return QString::fromLatin1(QUrl::toPercentEncoding(value, "*"));
}

QUrl TmdbAddon::url(QStringList segments, std::optional<QPair<QString, QString>> extra) const
{
    QString path = kBase + QString::fromLatin1(QUrl::toPercentEncoding(QStringLiteral(R"({"language":"%1"})").arg(m_settings->current().language), ":"));
    for (const QString &s : segments) path += "/" + QString::fromLatin1(QUrl::toPercentEncoding(s, ":"));
    if (extra) path += "/" + escape(extra->first) + "=" + escape(extra->second) + ".json";
    return QUrl::fromEncoded(path.toLatin1());
}

QCoro::Task<QJsonObject> TmdbAddon::get(QUrl url)
{
    QJsonDocument doc;
    try {
        doc = co_await Http::instance().getJson(url);
    } catch (const HttpError &e) {
        if (e.code > 0) throw HttpError(e.code, Strings::get("meta_error_server", {e.code}));
        throw;
    }
    co_return doc.object();
}

QCoro::Task<QList<MediaItem>> TmdbAddon::catalog(Media::Type type, QString id, std::optional<QPair<QString, QString>> extra)
{
    const QUrl u = extra ? url({"catalog", Media::stremio(type), id}, extra) : url({"catalog", Media::stremio(type), id + ".json"});
    const QJsonObject o = co_await get(u);
    QList<MediaItem> out;
    for (const QJsonValue &v : o["metas"].toArray())
        if (auto item = AddonMeta::fromJson(v.toObject()).toMediaItem(type)) out.append(*item);
    co_return out;
}

QCoro::Task<QList<MediaItem>> TmdbAddon::trending()
{
    auto movies = catalog(Media::Type::Movie, "tmdb.trending", QPair<QString, QString>("genre", "Week"));
    auto series = catalog(Media::Type::Tv, "tmdb.trending", QPair<QString, QString>("genre", "Week"));
    const auto m = co_await movies;
    const auto s = co_await series;
    co_return Async::interleave(m, s);
}

QCoro::Task<QList<MediaItem>> TmdbAddon::search(QString query)
{
    auto movies = Async::orDefault(catalog(Media::Type::Movie, "tmdb.search", QPair<QString, QString>("search", query)));
    auto series = Async::orDefault(catalog(Media::Type::Tv, "tmdb.search", QPair<QString, QString>("search", query)));
    QList<MediaItem> all = Async::interleave(co_await movies, co_await series);
    const QString q = query.trimmed().toLower();
    // Each list comes ranked by TMDB; titles that match what was typed go first.
    auto rank = [&](const MediaItem &item) {
        const QString t = item.title.toLower();
        if (t == q) return 0;
        if (t.startsWith(q)) return 1;
        if (t.contains(q)) return 2;
        return 3;
    };
    std::stable_sort(all.begin(), all.end(), [&](const MediaItem &a, const MediaItem &b) { return rank(a) < rank(b); });
    co_return all;
}

QCoro::Task<QList<MediaItem>> TmdbAddon::quickSearch(QString query)
{
    auto fetch = [](Media::Type type, QString query) -> QCoro::Task<QList<MediaItem>> {
        const QUrl u = QUrl::fromEncoded((kCinemeta + "catalog/" + Media::stremio(type) + "/top/search=" + escape(query) + ".json").toLatin1());
        QList<MediaItem> out;
        try {
            const QJsonDocument doc = co_await Http::instance().getJson(u);
            for (const QJsonValue &v : doc.object()["metas"].toArray())
                if (auto item = AddonMeta::fromJson(v.toObject()).toQuickItem(type)) out.append(*item);
        } catch (...) {
        }
        co_return out;
    };
    auto movies = fetch(Media::Type::Movie, query);
    auto series = fetch(Media::Type::Tv, query);
    co_return Async::interleave(co_await movies, co_await series);
}

QCoro::Task<QList<MediaItem>> TmdbAddon::personCredits(QString name)
{
    auto movies = Async::orDefault(catalog(Media::Type::Movie, "tmdb.search", QPair<QString, QString>("search", name)));
    auto series = Async::orDefault(catalog(Media::Type::Tv, "tmdb.search", QPair<QString, QString>("search", name)));
    const QList<MediaItem> all = co_await movies + co_await series;
    const QString lower = name.toLower();
    QList<MediaItem> out;
    QSet<QString> seen;
    for (const MediaItem &item : all) {
        if (item.posterPath.isEmpty() || item.year.isEmpty() || item.title.toLower().contains(lower)) continue;
        if (std::any_of(item.genres.begin(), item.genres.end(), [](const QString &g) { return kAppearanceGenres.contains(g); })) continue;
        if (seen.contains(item.key())) continue;
        seen.insert(item.key());
        out.append(item);
    }
    co_return out;
}

QCoro::Task<AddonMeta> TmdbAddon::meta(Media::Type type, int id)
{
    const QString key = m_settings->current().language + ":" + Media::stremio(type) + ":" + QString::number(id);
    if (auto it = m_metaCache.constFind(key); it != m_metaCache.constEnd()) co_return *it;
    const QJsonObject o = co_await get(url({"meta", Media::stremio(type), "tmdb:" + QString::number(id) + ".json"}));
    if (!o["meta"].isObject()) throw HttpError(404, Strings::get("meta_error_not_found"));
    const AddonMeta meta = AddonMeta::fromJson(o["meta"].toObject());
    m_metaCache.insert(key, meta);
    co_return meta;
}

QCoro::Task<std::optional<MediaItem>> TmdbAddon::itemByImdb(Media::Type type, QString imdbId)
{
    const QJsonObject o = co_await get(url({"meta", Media::stremio(type), imdbId + ".json"}));
    if (!o["meta"].isObject()) co_return std::nullopt;
    const AddonMeta meta = AddonMeta::fromJson(o["meta"].toObject());
    const auto item = meta.toMediaItem(type);
    if (item) m_metaCache.insert(m_settings->current().language + ":" + Media::stremio(type) + ":" + QString::number(item->id), meta);
    co_return item;
}

QCoro::Task<QString> TmdbAddon::logo(Media::Type type, int id)
{
    const AddonMeta m = co_await meta(type, id);
    co_return tmdbPath(m.logo);
}

QCoro::Task<Details> TmdbAddon::details(Media::Type type, int id)
{
    const AddonMeta m = co_await meta(type, id);
    const auto item = m.toMediaItem(type);
    if (!item) throw HttpError(200, Strings::get("meta_error_incomplete"));
    QMap<int, int> perSeason;
    for (const Episode &e : m.episodes())
        if (e.season > 0) perSeason[e.season]++;
    Details d;
    d.item = *item;
    d.genres = m.genres;
    d.runtime = parseRuntime(m.runtime);
    for (auto it = perSeason.begin(); it != perSeason.end(); ++it)
        d.seasons.append({it.key(), Strings::get("common_season_n", {it.key()}), it.value()});
    for (int i = 0; i < m.cast.size() && i < 20; ++i) {
        const AddonCast &c = m.cast[i];
        CastMember member;
        member.id = i;
        member.name = c.name;
        member.character = nonBlank(c.character);
        member.profilePath = tmdbPath(c.photo);
        d.cast.append(member);
    }
    if (m.imdbId.startsWith(QLatin1String("tt"))) d.imdbId = m.imdbId;
    d.logoPath = tmdbPath(m.logo);
    d.status = m.status;
    d.certification = nonBlank(m.ageRating);
    co_return d;
}

QCoro::Task<QList<Episode>> TmdbAddon::season(int tvId, int number)
{
    const AddonMeta m = co_await meta(Media::Type::Tv, tvId);
    QList<Episode> out;
    for (const Episode &e : m.episodes())
        if (e.season == number) out.append(e);
    std::sort(out.begin(), out.end(), [](const Episode &a, const Episode &b) { return a.number < b.number; });
    co_return out;
}

QCoro::Task<QList<MediaItem>> TmdbAddon::similar(Details details)
{
    if (details.genres.isEmpty()) co_return {};
    const QList<MediaItem> all = co_await catalog(details.item.type, "tmdb.top", QPair<QString, QString>("genre", details.genres.first()));
    QList<MediaItem> out;
    for (const MediaItem &m : all)
        if (m.id != details.item.id && !m.posterPath.isEmpty()) out.append(m);
    co_return out;
}
