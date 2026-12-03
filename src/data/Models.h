#pragma once

#include <QDate>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVariant>

namespace Media {
Q_NAMESPACE
/** Written by name ("Movie", "Tv"), like the Kotlin enum. */
enum class Type { Movie, Tv };
Q_ENUM_NS(Type)

inline QString tmdb(Type t) { return t == Type::Movie ? QStringLiteral("movie") : QStringLiteral("tv"); }
inline QString stremio(Type t) { return t == Type::Movie ? QStringLiteral("movie") : QStringLiteral("series"); }
inline std::optional<Type> fromTmdb(const QString &v)
{
    if (v == QLatin1String("movie")) return Type::Movie;
    if (v == QLatin1String("tv")) return Type::Tv;
    return std::nullopt;
}
inline std::optional<Type> fromStremio(const QString &v)
{
    if (v == QLatin1String("movie")) return Type::Movie;
    if (v == QLatin1String("series") || v == QLatin1String("tv")) return Type::Tv;
    return std::nullopt;
}
/** QML passes types as their names. */
inline Type fromName(const QString &v) { return v == QLatin1String("Tv") ? Type::Tv : Type::Movie; }
inline QString name(Type t) { return t == Type::Tv ? QStringLiteral("Tv") : QStringLiteral("Movie"); }
}

/** A title as it appears in lists (posters, search results, rows). */
struct MediaItem
{
    Q_GADGET
    Q_PROPERTY(int id MEMBER id)
    Q_PROPERTY(Media::Type type MEMBER type)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(QString posterPath MEMBER posterPath)
    Q_PROPERTY(QString backdropPath MEMBER backdropPath)
    Q_PROPERTY(QString overview MEMBER overview)
    Q_PROPERTY(QString year MEMBER year)
    Q_PROPERTY(double rating MEMBER rating)
    Q_PROPERTY(QList<int> genreIds MEMBER genreIds)
    Q_PROPERTY(QStringList genres MEMBER genres)
    Q_PROPERTY(QString imdbId MEMBER imdbId)
public:
    bool operator==(const MediaItem &) const = default;
    int id = 0;
    Media::Type type = Media::Type::Movie;
    QString title;
    QString posterPath;
    QString backdropPath;
    QString overview = QStringLiteral("");
    QString year;
    double rating = 0;
    QList<int> genreIds;
    /** Genre names, when the source gives names instead of ids. */
    QStringList genres;
    /** The IMDb id, when the source gives it. A quick search result has only this until its TMDB
     *  [id] is known: [id] is 0 then. */
    QString imdbId;

    /** "movie:550" — the key previews and lists use. */
    QString key() const { return Media::tmdb(type) + ":" + QString::number(id); }
};

struct HeroItem
{
    Q_GADGET
    Q_PROPERTY(MediaItem item MEMBER item)
    Q_PROPERTY(QString logoPath MEMBER logoPath)
    Q_PROPERTY(QStringList genres MEMBER genres)
public:
    bool operator==(const HeroItem &) const = default;
    MediaItem item;
    QString logoPath;
    QStringList genres;
};

/** [personId] is TMDB's person id, known only with a TMDB key; without one, the person is found by name. */
struct CastMember
{
    Q_GADGET
    Q_PROPERTY(int id MEMBER id)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString character MEMBER character)
    Q_PROPERTY(QString profilePath MEMBER profilePath)
    Q_PROPERTY(QVariant personId MEMBER personId)
public:
    bool operator==(const CastMember &) const = default;
    int id = 0;
    QString name;
    QString character;
    QString profilePath;
    QVariant personId;
};

struct SeasonInfo
{
    Q_GADGET
    Q_PROPERTY(int number MEMBER number)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(int episodeCount MEMBER episodeCount)
public:
    bool operator==(const SeasonInfo &) const = default;
    int number = 0;
    QString name;
    int episodeCount = 0;
};

struct Episode
{
    Q_GADGET
    Q_PROPERTY(int season MEMBER season)
    Q_PROPERTY(int number MEMBER number)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString overview MEMBER overview)
    Q_PROPERTY(QString stillPath MEMBER stillPath)
    Q_PROPERTY(QVariant runtime MEMBER runtime)
    Q_PROPERTY(QString airDate MEMBER airDate)
    Q_PROPERTY(bool released READ released STORED false)
public:
    bool operator==(const Episode &) const = default;
    int season = 0;
    int number = 0;
    QString name;
    QString overview;
    QString stillPath;
    QVariant runtime;
    QString airDate;

    bool released() const { return airDate.isEmpty() || airDate <= QDate::currentDate().toString(Qt::ISODate); }
};

struct WatchProvider
{
    Q_GADGET
    Q_PROPERTY(int id MEMBER id)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString logoPath MEMBER logoPath)
public:
    bool operator==(const WatchProvider &) const = default;
    int id = 0;
    QString name;
    QString logoPath;
};

/** Legal services that have a title in the user's region (TMDB's data, from JustWatch). */
struct WatchProviders
{
    Q_GADGET
    Q_PROPERTY(QString link MEMBER link)
    Q_PROPERTY(QList<WatchProvider> stream MEMBER stream)
    Q_PROPERTY(QList<WatchProvider> free MEMBER free)
    Q_PROPERTY(QList<WatchProvider> rent MEMBER rent)
    Q_PROPERTY(QList<WatchProvider> buy MEMBER buy)
    Q_PROPERTY(bool isEmpty READ isEmpty STORED false)
public:
    bool operator==(const WatchProviders &) const = default;
    QString link;
    QList<WatchProvider> stream;
    QList<WatchProvider> free;
    QList<WatchProvider> rent;
    QList<WatchProvider> buy;
    bool isEmpty() const { return stream.isEmpty() && free.isEmpty() && rent.isEmpty() && buy.isEmpty(); }
};

struct Details
{
    Q_GADGET
    Q_PROPERTY(MediaItem item MEMBER item)
    Q_PROPERTY(QString tagline MEMBER tagline)
    Q_PROPERTY(QStringList genres MEMBER genres)
    Q_PROPERTY(QVariant runtime MEMBER runtime)
    Q_PROPERTY(QList<SeasonInfo> seasons MEMBER seasons)
    Q_PROPERTY(QList<CastMember> cast MEMBER cast)
    Q_PROPERTY(QList<MediaItem> recommendations MEMBER recommendations)
    Q_PROPERTY(QString imdbId MEMBER imdbId)
    Q_PROPERTY(QString logoPath MEMBER logoPath)
    Q_PROPERTY(QString status MEMBER status)
    Q_PROPERTY(QString certification MEMBER certification)
    Q_PROPERTY(QVariant collectionId MEMBER collectionId)
    Q_PROPERTY(QVariant providers READ providersQml STORED false)
public:
    bool operator==(const Details &) const = default;
    MediaItem item;
    QString tagline;
    QStringList genres;
    QVariant runtime;
    QList<SeasonInfo> seasons;
    QList<CastMember> cast;
    QList<MediaItem> recommendations;
    QString imdbId;
    QString logoPath;
    QString status;
    QString certification;
    /** TMDB's collection for a movie (direct API only); without a key, sagas come from Wikidata. */
    QVariant collectionId;
    /** Where the title streams, rents or sells in the region (direct API only). */
    std::optional<WatchProviders> providers;

    QVariant providersQml() const;
};

/** An actor or director: who they are and what they were in, best known first. */
struct Person
{
    Q_GADGET
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString profilePath MEMBER profilePath)
    Q_PROPERTY(QString biography MEMBER biography)
    Q_PROPERTY(QString department MEMBER department)
    Q_PROPERTY(QString birthday MEMBER birthday)
    Q_PROPERTY(QString deathday MEMBER deathday)
    Q_PROPERTY(QString birthplace MEMBER birthplace)
    Q_PROPERTY(QList<MediaItem> knownFor MEMBER knownFor)
    Q_PROPERTY(QList<MediaItem> credits MEMBER credits)
public:
    bool operator==(const Person &) const = default;
    QString name;
    QString profilePath;
    QString biography;
    QString department;
    QString birthday;
    QString deathday;
    QString birthplace;
    /** Most known titles first. */
    QList<MediaItem> knownFor;
    /** Everything, newest first. */
    QList<MediaItem> credits;
};

/** The movies of a saga, in release order. */
struct Saga
{
    Q_GADGET
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QList<MediaItem> parts MEMBER parts)
public:
    bool operator==(const Saga &) const = default;
    QString name;
    QList<MediaItem> parts;
};

/** Image URLs from TMDB paths at the size each place needs; full URLs (other hosts) pass through. */
namespace Img {
inline QString url(const QString &path, const QString &size)
{
    if (path.isEmpty()) return {};
    return path.startsWith(QLatin1String("http")) ? path : QStringLiteral("https://image.tmdb.org/t/p/") + size + path;
}
inline QString poster(const QString &path, const QString &size = QStringLiteral("w342")) { return url(path, size); }
inline QString backdrop(const QString &path, const QString &size = QStringLiteral("w1280")) { return url(path, size); }
inline QString still(const QString &path, const QString &size = QStringLiteral("w300")) { return url(path, size); }
inline QString logo(const QString &path, const QString &size = QStringLiteral("w500")) { return url(path, size); }
inline QString profile(const QString &path, const QString &size = QStringLiteral("w185")) { return url(path, size); }
}
