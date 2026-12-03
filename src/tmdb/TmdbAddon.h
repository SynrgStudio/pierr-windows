#pragma once

#include "Models.h"

#include <QHash>
#include <QJsonObject>
#include <QUrl>

#include <QCoro/QCoroTask>

#include <optional>

class SettingsRepository;

struct AddonVideo
{
    QString id, name, title, thumbnail, overview, description, runtime, released, firstAired;
    std::optional<int> season, episode, number;
};

struct AddonCast
{
    QString name, character, photo;
};

/** A title in the Stremio addon protocol (the TMDB addon's and Cinemeta's answers). */
struct AddonMeta
{
    QString id, name, poster, background, logo, description, releaseInfo, year, imdbRating, runtime, status, ageRating, imdbId;
    QStringList genres;
    QList<AddonVideo> videos;
    QList<AddonCast> cast;

    static AddonMeta fromJson(const QJsonObject &o);
    std::optional<MediaItem> toMediaItem(Media::Type type) const;
    /** A Cinemeta result: IMDb id only, so its id is 0 until it is resolved. */
    std::optional<MediaItem> toQuickItem(Media::Type type) const;
    QList<Episode> episodes() const;
};

/**
 * TMDB data without a key of our own: the community "TMDB addon" for Stremio asks TMDB with its
 * key and answers in the addon protocol, in the language we pass in its config. Same numeric ids
 * and image.tmdb.org images as the direct API, so saved progress and lists work with either.
 */
class TmdbAddon
{
public:
    static constexpr const char *Host = "tmdb.elfhosted.com";

    explicit TmdbAddon(SettingsRepository *settings) : m_settings(settings) {}

    /** A catalog page; [extra] is one Stremio extra such as {"genre", "Comedia"}. */
    QCoro::Task<QList<MediaItem>> catalog(Media::Type type, QString id, std::optional<QPair<QString, QString>> extra = std::nullopt);
    QCoro::Task<QList<MediaItem>> trending();
    QCoro::Task<QList<MediaItem>> search(QString query);
    /** Stremio's own catalog (Cinemeta): quicker than the addon, and it matches other languages. */
    QCoro::Task<QList<MediaItem>> quickSearch(QString query);
    /** A person's titles without a key (the addon's search for their name). */
    QCoro::Task<QList<MediaItem>> personCredits(QString name);
    QCoro::Task<AddonMeta> meta(Media::Type type, int id);
    /** The title behind an IMDb id (Stremio's library uses IMDb ids). */
    QCoro::Task<std::optional<MediaItem>> itemByImdb(Media::Type type, QString imdbId);
    QCoro::Task<QString> logo(Media::Type type, int id);
    QCoro::Task<Details> details(Media::Type type, int id);
    QCoro::Task<QList<Episode>> season(int tvId, int number);
    /** "More like this": the most popular titles of the same main genre. */
    QCoro::Task<QList<MediaItem>> similar(Details details);

    /** image.tmdb.org URLs become TMDB paths, so the UI can pick the size; other URLs stay whole. */
    static QString tmdbPath(const QString &url);
    /** "2h19min", "56min" or "1h" in minutes (null when there is none). */
    static QVariant parseRuntime(const QString &text);
    static QString escape(const QString &value);

private:
    QUrl url(QStringList segments, std::optional<QPair<QString, QString>> extra = std::nullopt) const;
    QCoro::Task<QJsonObject> get(QUrl url);

    SettingsRepository *m_settings;
    QHash<QString, AddonMeta> m_metaCache;
};
