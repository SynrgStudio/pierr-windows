#pragma once

#include "Progress.h"

/** What the player is asked to play: a movie or episode, from a source, from a position. */
struct PlaybackRequest
{
    Q_GADGET
    Q_PROPERTY(Media::Type type MEMBER type)
    Q_PROPERTY(int tmdbId MEMBER tmdbId)
    Q_PROPERTY(QString imdbId MEMBER imdbId)
    Q_PROPERTY(QVariant season MEMBER season)
    Q_PROPERTY(QVariant episode MEMBER episode)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(QString episodeTitle MEMBER episodeTitle)
    Q_PROPERTY(QString poster MEMBER poster)
    Q_PROPERTY(QString backdrop MEMBER backdrop)
    Q_PROPERTY(QString still MEMBER still)
    Q_PROPERTY(SavedStream stream MEMBER stream)
    Q_PROPERTY(qint64 startPositionMs MEMBER startPositionMs)
    /** Nothing plays before this (a download of only the rest of the video): seeks stop here. */
    Q_PROPERTY(qint64 minPositionMs MEMBER minPositionMs)
    Q_PROPERTY(QString progressKey READ progressKey STORED false)
    Q_PROPERTY(QString displaySubtitle READ displaySubtitle STORED false)
    Q_PROPERTY(bool isLocal READ isLocal STORED false)
public:
    bool operator==(const PlaybackRequest &) const = default;
    Media::Type type = Media::Type::Movie;
    int tmdbId = 0;
    QString imdbId;
    QVariant season;
    QVariant episode;
    QString title;
    QString episodeTitle;
    QString poster;
    QString backdrop;
    QString still;
    SavedStream stream;
    qint64 startPositionMs = 0;
    qint64 minPositionMs = 0;

    QString progressKey() const { return ProgressEntry::makeKey(type, tmdbId, season, episode); }
    QString stremioType() const { return Media::stremio(type); }
    /** "tt…" for a movie, "tt…:season:episode" for an episode; empty without an IMDb id. */
    QString stremioId() const;
    /** A downloaded file: plays without internet. */
    bool isLocal() const { return stream.url.startsWith(QLatin1String("file:")); }
    /** "S1 · E2 — Title" for an episode, empty for a movie. */
    QString displaySubtitle() const;

    /** Plays [entry] again with the source it was last played with, from where it was left. */
    static PlaybackRequest resume(const ProgressEntry &entry, const SavedStream &stream);
};

/** Stremio subtitle addons use ISO 639-2 ("spa", "eng", "pob"); the player wants ISO 639-1. */
namespace Languages {
QString toIso2(const QString &lang);
bool matches(const QString &lang, const QString &iso2);
/** The language's name in the app's language, e.g. "Spanish" or "Español". */
QString label(const QString &lang);
}
