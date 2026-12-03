#pragma once

#include "Models.h"
#include "TmdbAddon.h"
#include "TmdbApi.h"
#include "Wikidata.h"

#include <QHash>
#include <QObject>

#include <QCoro/QCoroTask>

#include <functional>
#include <memory>
#include <optional>

class SettingsRepository;

/** A Home row: [titleKey] is a string name, translated when shown. */
struct HomeRowSpec
{
    QString key;
    QString titleKey;
    std::function<QCoro::Task<QList<MediaItem>>()> load;
};

/**
 * Where titles, images and episodes come from. Without a key (the default) the TMDB addon answers;
 * with a personal TMDB key saved in Settings, TMDB itself, which adds recommendations, age ratings
 * and a few more home rows. Both use TMDB ids, so nothing saved depends on the mode.
 */
class Metadata
{
public:
    explicit Metadata(SettingsRepository *settings);

    bool hasKey() const;

    QCoro::Task<QList<MediaItem>> trending();
    QCoro::Task<QList<MediaItem>> search(QString query);

    /**
     * Search results as they come in. With a key, TMDB answers at once. Without one, Stremio's
     * catalog answers first with titles known only by IMDb id (id 0); the first ones get their
     * TMDB id right away, and the addon's own search, when it arrives, fills in ids and adds what
     * the catalog didn't find. Entries keep their place and poster as they change. [update] gets
     * every new list until [cancelled] says the query changed.
     */
    void searchAsYouType(QString query, std::function<void(const QList<MediaItem> &)> update, std::shared_ptr<bool> cancelled);

    /** A search result with its TMDB id: [item] itself if it has one, else looked up by IMDb id. */
    QCoro::Task<std::optional<MediaItem>> resolve(MediaItem item);

    QCoro::Task<Details> details(Media::Type type, int id);
    QCoro::Task<QList<Episode>> season(int tvId, int number);
    QCoro::Task<QString> logo(Media::Type type, int id);
    /** Genre names by TMDB id; only the direct API needs them (addon items carry names). */
    QCoro::Task<QMap<int, QString>> genreNames();
    /** A person by TMDB id (needs a key). */
    QCoro::Task<Person> person(int id);
    /** Without a key: the titles the addon's search finds for a name. */
    QCoro::Task<QList<MediaItem>> personCredits(QString name);
    /** Without a key: everything a person was in, from Wikidata (no posters; see item()). */
    QCoro::Task<std::optional<QList<Wikidata::Work>>> filmography(QString titleImdb, QString name);
    /** One title as a list item (its poster and name in the metadata language). */
    QCoro::Task<std::optional<MediaItem>> item(Media::Type type, int id);
    /** The saga a movie belongs to: TMDB's collection with a key, Wikidata's film series without one. */
    QCoro::Task<std::optional<Saga>> saga(Details details);
    QCoro::Task<QList<MediaItem>> recommendations(Details details);
    /** The title behind a Stremio id: an IMDb id ("tt…") or "tmdb:123". Other catalogs' ids give null. */
    QCoro::Task<std::optional<MediaItem>> itemByStremioId(Media::Type type, QString id);

    QList<HomeRowSpec> homeRows();

    TmdbAddon &addon() { return m_addon; }

private:
    QString imdbKey(const QString &imdb) const;
    QString wikiLanguage() const;

    SettingsRepository *m_settings;
    TmdbApi m_api;
    TmdbAddon m_addon;
    Wikidata m_wikidata;
    /** Titles already looked up by IMDb id, per metadata language. */
    QHash<QString, MediaItem> m_byImdb;
};
