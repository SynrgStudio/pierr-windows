#include "Metadata.h"

#include "Async.h"
#include "Settings.h"

namespace {
/** Quick results whose TMDB id is looked up at once (about 0.3–0.9 s each, 6 at a time). */
constexpr int kQuickResolve = 12;

bool sameTitle(const MediaItem &a, const MediaItem &b)
{
    return a.type == b.type && ((!a.imdbId.isEmpty() && a.imdbId == b.imdbId) || (a.id != 0 && a.id == b.id));
}

/** The TMDB title's id and text in the metadata language, keeping the poster already on screen. */
MediaItem resolvedAs(const MediaItem &shown, const MediaItem &tmdb)
{
    MediaItem out = tmdb;
    if (!shown.posterPath.isEmpty()) out.posterPath = shown.posterPath;
    if (!shown.imdbId.isEmpty()) out.imdbId = shown.imdbId;
    return out;
}

/** The addon filters by genre *name*, spelled in the metadata language. */
struct AddonGenres
{
    QString animation, sciFi, comedy, horror;
};

AddonGenres addonGenres(const QString &language)
{
    if (language.startsWith(QLatin1String("es"))) return {"Animación", "Ciencia ficción", "Comedia", "Terror"};
    if (language.startsWith(QLatin1String("pt"))) return {"Animação", "Ficção científica", "Comédia", "Terror"};
    return {"Animation", "Science Fiction", "Comedy", "Horror"};
}

using Extra = QPair<QString, QString>;

// Row loaders are plain lambdas over these: a lambda that is itself a coroutine would read its
// captures from the std::function, which may be gone before the request ends.
QCoro::Task<QList<MediaItem>> dropped(QCoro::Task<QList<MediaItem>> task, int n)
{
    const QList<MediaItem> list = co_await task;
    co_return list.mid(std::min<qsizetype>(n, list.size()));
}

QCoro::Task<QList<MediaItem>> withGenre(QCoro::Task<QList<MediaItem>> task, QString genre)
{
    QList<MediaItem> out;
    for (const MediaItem &m : co_await task)
        if (m.genres.contains(genre)) out.append(m);
    co_return out;
}
}

Metadata::Metadata(SettingsRepository *settings) : m_settings(settings), m_api(settings), m_addon(settings) {}

bool Metadata::hasKey() const { return !m_settings->current().tmdbKey.trimmed().isEmpty(); }
QString Metadata::wikiLanguage() const { return m_settings->current().language.section('-', 0, 0); }
QString Metadata::imdbKey(const QString &imdb) const { return m_settings->current().language + ":" + imdb; }

QCoro::Task<QList<MediaItem>> Metadata::trending()
{
    if (hasKey()) co_return co_await m_api.trending();
    co_return co_await m_addon.trending();
}

QCoro::Task<QList<MediaItem>> Metadata::search(QString query)
{
    if (hasKey()) co_return co_await m_api.search(query);
    co_return co_await m_addon.search(query);
}

void Metadata::searchAsYouType(QString query, std::function<void(const QList<MediaItem> &)> update, std::shared_ptr<bool> cancelled)
{
    struct Run
    {
        QList<MediaItem> items;
        std::function<void(const QList<MediaItem> &)> update;
        std::shared_ptr<bool> cancelled;
        void change(const std::function<QList<MediaItem>(const QList<MediaItem> &)> &fn)
        {
            if (*cancelled) return;
            items = fn(items);
            update(items);
        }
    };
    auto run = std::make_shared<Run>(Run{{}, std::move(update), cancelled});

    if (hasKey()) {
        Async::launch([this, query, run]() -> QCoro::Task<void> {
            const QList<MediaItem> found = co_await m_api.search(query);
            run->change([&](const QList<MediaItem> &) { return found; });
        });
        return;
    }

    // Stremio's catalog first, then the first results' TMDB ids.
    Async::launch([this, query, run]() -> QCoro::Task<void> {
        QList<MediaItem> quick = co_await m_addon.quickSearch(query);
        if (*run->cancelled) co_return;
        for (MediaItem &q : quick)
            if (auto it = m_byImdb.constFind(imdbKey(q.imdbId)); !q.imdbId.isEmpty() && it != m_byImdb.constEnd()) q = resolvedAs(q, *it);
        run->change([&](const QList<MediaItem> &found) {
            QList<MediaItem> out;
            for (const MediaItem &q : quick) {
                auto f = std::find_if(found.begin(), found.end(), [&](const MediaItem &x) { return sameTitle(x, q); });
                out.append(f != found.end() ? resolvedAs(q, *f) : q);
            }
            for (const MediaItem &f : found)
                if (std::none_of(quick.begin(), quick.end(), [&](const MediaItem &q) { return sameTitle(q, f); })) out.append(f);
            return out;
        });
        QList<MediaItem> toResolve;
        for (int i = 0; i < quick.size() && i < kQuickResolve; ++i)
            if (quick[i].id == 0) toResolve.append(quick[i]);
        co_await Async::mapLimited<bool>(toResolve, 6, [this, run](MediaItem q) -> QCoro::Task<bool> {
            if (*run->cancelled) co_return false;
            const auto resolved = co_await resolve(q);
            if (!resolved) co_return false;
            run->change([&](const QList<MediaItem> &list) {
                QList<MediaItem> out = list;
                for (MediaItem &item : out)
                    if (item.id == 0 && sameTitle(item, q)) item = resolvedAs(item, *resolved);
                return out;
            });
            co_return true;
        });
    });

    // The addon's own search: ids for the rest, and what the catalog didn't find.
    Async::launch([this, query, run]() -> QCoro::Task<void> {
        const QList<MediaItem> full = co_await Async::orDefault(m_addon.search(query));
        for (const MediaItem &f : full)
            if (!f.imdbId.isEmpty()) m_byImdb.insert(imdbKey(f.imdbId), f);
        run->change([&](const QList<MediaItem> &list) {
            QList<MediaItem> out;
            for (const MediaItem &e : list) {
                if (e.id != 0) {
                    out.append(e);
                    continue;
                }
                auto f = std::find_if(full.begin(), full.end(), [&](const MediaItem &x) { return sameTitle(x, e); });
                out.append(f != full.end() ? resolvedAs(e, *f) : e);
            }
            for (const MediaItem &f : full)
                if (std::none_of(list.begin(), list.end(), [&](const MediaItem &x) { return sameTitle(x, f); })) out.append(f);
            return out;
        });
    });
}

QCoro::Task<std::optional<MediaItem>> Metadata::resolve(MediaItem item)
{
    if (item.id != 0) co_return item;
    if (item.imdbId.isEmpty()) co_return std::nullopt;
    if (auto it = m_byImdb.constFind(imdbKey(item.imdbId)); it != m_byImdb.constEnd()) co_return resolvedAs(item, *it);
    std::optional<MediaItem> found;
    try {
        found = co_await m_addon.itemByImdb(item.type, item.imdbId);
    } catch (...) {
    }
    if (!found) co_return std::nullopt;
    m_byImdb.insert(imdbKey(item.imdbId), *found);
    co_return resolvedAs(item, *found);
}

QCoro::Task<Details> Metadata::details(Media::Type type, int id)
{
    if (hasKey()) co_return co_await m_api.details(type, id);
    co_return co_await m_addon.details(type, id);
}

QCoro::Task<QList<Episode>> Metadata::season(int tvId, int number)
{
    if (hasKey()) co_return co_await m_api.season(tvId, number);
    co_return co_await m_addon.season(tvId, number);
}

QCoro::Task<QString> Metadata::logo(Media::Type type, int id)
{
    if (hasKey()) co_return co_await m_api.logo(type, id);
    co_return co_await m_addon.logo(type, id);
}

QCoro::Task<QMap<int, QString>> Metadata::genreNames()
{
    if (hasKey()) co_return co_await m_api.genreNames();
    co_return {};
}

QCoro::Task<Person> Metadata::person(int id) { co_return co_await m_api.person(id); }

QCoro::Task<QList<MediaItem>> Metadata::personCredits(QString name) { co_return co_await m_addon.personCredits(name); }

QCoro::Task<std::optional<QList<Wikidata::Work>>> Metadata::filmography(QString titleImdb, QString name)
{
    try {
        co_return co_await m_wikidata.filmography(titleImdb, name, wikiLanguage());
    } catch (...) {
        co_return std::nullopt;
    }
}

QCoro::Task<std::optional<MediaItem>> Metadata::item(Media::Type type, int id)
{
    try {
        if (hasKey()) co_return (co_await m_api.details(type, id)).item;
        co_return (co_await m_addon.meta(type, id)).toMediaItem(type);
    } catch (...) {
        co_return std::nullopt;
    }
}

QCoro::Task<std::optional<Saga>> Metadata::saga(Details details)
{
    if (details.item.type != Media::Type::Movie) co_return std::nullopt;
    if (hasKey()) {
        if (!details.collectionId.isValid()) co_return std::nullopt;
        try {
            co_return co_await m_api.collection(details.collectionId.toInt());
        } catch (...) {
            co_return std::nullopt;
        }
    }
    if (details.imdbId.isEmpty()) co_return std::nullopt;
    std::optional<Wikidata::SagaRef> ref;
    try {
        ref = co_await m_wikidata.saga(details.imdbId, wikiLanguage());
    } catch (...) {
    }
    if (!ref) co_return std::nullopt;
    const auto parts = co_await Async::mapLimited<std::optional<MediaItem>>(ref->tmdbIds, 6, [this](int id) { return item(Media::Type::Movie, id); });
    Saga saga{ref->name, {}};
    for (const auto &p : parts)
        if (p) saga.parts.append(*p);
    if (saga.parts.size() < 2) co_return std::nullopt;
    co_return saga;
}

QCoro::Task<QList<MediaItem>> Metadata::recommendations(Details details)
{
    if (hasKey()) co_return details.recommendations;
    co_return co_await m_addon.similar(details);
}

QCoro::Task<std::optional<MediaItem>> Metadata::itemByStremioId(Media::Type type, QString id)
{
    if (id.startsWith(QLatin1String("tt"))) co_return co_await m_addon.itemByImdb(type, id);
    if (id.startsWith(QLatin1String("tmdb:"))) {
        bool ok = false;
        const int tmdb = id.mid(5).toInt(&ok);
        if (ok) co_return (co_await details(type, tmdb)).item;
    }
    co_return std::nullopt;
}

QList<HomeRowSpec> Metadata::homeRows()
{
    using T = Media::Type;
    if (hasKey()) {
        TmdbApi *api = &m_api;
        return {
            {"trending", "meta_row_trending", [api]() { return dropped(api->trending(), 6); }},
            {"movies", "meta_row_popular_movies", [api]() { return api->list(T::Movie, "popular"); }},
            {"series", "meta_row_popular_series", [api]() { return api->list(T::Tv, "popular"); }},
            {"cinema", "meta_row_now_playing", [api]() { return api->list(T::Movie, "now_playing"); }},
            {"anime", "meta_row_anime", [api]() {
                 return api->discover(T::Tv, {{"with_genres", "16"}, {"with_original_language", "ja"}, {"sort_by", "popularity.desc"}, {"vote_count.gte", "50"}});
             }},
            {"top_movies", "meta_row_top_movies", [api]() { return api->list(T::Movie, "top_rated"); }},
            {"top_series", "meta_row_top_series", [api]() { return api->list(T::Tv, "top_rated"); }},
            {"airing", "meta_row_airing", [api]() { return api->list(T::Tv, "on_the_air"); }},
        };
    }
    TmdbAddon *addon = &m_addon;
    const AddonGenres genres = addonGenres(m_settings->current().language);
    return {
        {"trending", "meta_row_trending", [addon]() { return dropped(addon->trending(), 6); }},
        {"movies", "meta_row_popular_movies", [addon]() { return addon->catalog(T::Movie, "tmdb.top"); }},
        {"series", "meta_row_popular_series", [addon]() { return addon->catalog(T::Tv, "tmdb.top"); }},
        {"cinema", "meta_row_new_releases", [addon]() { return addon->catalog(T::Movie, "tmdb.latest"); }},
        {"anime", "meta_row_anime", [addon, genres]() { return withGenre(addon->catalog(T::Tv, "tmdb.language", Extra("genre", "Japanese")), genres.animation); }},

        {"new_series", "meta_row_new_series", [addon]() { return addon->catalog(T::Tv, "tmdb.latest"); }},
        {"scifi", "meta_row_scifi", [addon, genres]() { return addon->catalog(T::Movie, "tmdb.top", Extra("genre", genres.sciFi)); }},
        {"comedy", "meta_row_comedy", [addon, genres]() { return addon->catalog(T::Movie, "tmdb.top", Extra("genre", genres.comedy)); }},
        {"horror", "meta_row_horror", [addon, genres]() { return addon->catalog(T::Movie, "tmdb.top", Extra("genre", genres.horror)); }},
    };
}
