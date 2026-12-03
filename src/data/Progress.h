#pragma once

#include "JsonStore.h"
#include "Models.h"

#include <QMap>
#include <QObject>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

/** What is needed to play a source again (a torrent hash keeps working; debrid URLs may expire). */
struct SavedStream
{
    Q_GADGET
    Q_PROPERTY(QString url MEMBER url)
    Q_PROPERTY(QString infoHash MEMBER infoHash)
    Q_PROPERTY(QVariant fileIdx MEMBER fileIdx)
    Q_PROPERTY(QStringList trackers MEMBER trackers)
    Q_PROPERTY(QString filename MEMBER filename)
    Q_PROPERTY(QVariantMap headers MEMBER headers)
    Q_PROPERTY(QString addonName MEMBER addonName)
    Q_PROPERTY(QString label MEMBER label)
    Q_PROPERTY(QString bingeGroup MEMBER bingeGroup)
public:
    bool operator==(const SavedStream &) const = default;
    QString url;
    QString infoHash;
    QVariant fileIdx;
    QStringList trackers;
    QString filename;
    QVariantMap headers;
    QString addonName;
    QString label;
    QString bingeGroup;

    bool isEmpty() const { return url.isEmpty() && infoHash.isEmpty(); }
    /** Can play right now: a link (a downloaded file only while it exists), or a torrent with the engine. */
    bool playable(bool torrents) const;
};

struct ProgressEntry
{
    Q_GADGET
    Q_PROPERTY(QString key MEMBER key)
    Q_PROPERTY(Media::Type type MEMBER type)
    Q_PROPERTY(int tmdbId MEMBER tmdbId)
    Q_PROPERTY(QVariant season MEMBER season)
    Q_PROPERTY(QVariant episode MEMBER episode)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(QString episodeTitle MEMBER episodeTitle)
    Q_PROPERTY(QString poster MEMBER poster)
    Q_PROPERTY(QString backdrop MEMBER backdrop)
    Q_PROPERTY(QString still MEMBER still)
    Q_PROPERTY(QString imdbId MEMBER imdbId)
    Q_PROPERTY(qint64 positionMs MEMBER positionMs)
    Q_PROPERTY(qint64 durationMs MEMBER durationMs)
    Q_PROPERTY(qint64 updatedAt MEMBER updatedAt)
    Q_PROPERTY(QVariant lastStream READ lastStreamVariant WRITE setLastStreamVariant)
    Q_PROPERTY(QVariant elsewhere READ elsewhereVariant WRITE setElsewhereVariant)
    Q_PROPERTY(double fraction READ fraction STORED false)
    Q_PROPERTY(bool finished READ finished STORED false)
    Q_PROPERTY(int remainingMin READ remainingMin STORED false)
public:
    bool operator==(const ProgressEntry &) const = default;
    static constexpr double Finished = 0.92;

    QString key;
    Media::Type type = Media::Type::Movie;
    int tmdbId = 0;
    QVariant season;
    QVariant episode;
    QString title;
    QString episodeTitle;
    QString poster;
    QString backdrop;
    QString still;
    QString imdbId;
    qint64 positionMs = 0;
    qint64 durationMs = 0;
    qint64 updatedAt = 0;
    std::optional<SavedStream> lastStream;
    /** The position came from the Stremio account, newer than anything played here: it was left on
     *  another device (the phone, Stremio). Playing it here saves a new entry, which clears it.
     *  Written only when true, like the Android app (it leaves defaults out). */
    bool elsewhere = false;

    double fraction() const { return durationMs > 0 ? std::clamp(double(positionMs) / durationMs, 0.0, 1.0) : 0.0; }
    bool finished() const { return durationMs > 0 && fraction() >= Finished; }
    int remainingMin() const { return std::max<qint64>(0, (durationMs - positionMs) / 60'000); }

    QVariant lastStreamVariant() const { return Json::variant(lastStream); }
    void setLastStreamVariant(const QVariant &v) { lastStream = Json::optional<SavedStream>(v); }
    QVariant elsewhereVariant() const { return elsewhere ? QVariant(true) : QVariant(); }
    void setElsewhereVariant(const QVariant &v) { elsewhere = v.toBool(); }

    static QString makeKey(Media::Type type, int id, QVariant season = {}, QVariant episode = {});
};

struct IntroSkip
{
    Q_GADGET
    Q_PROPERTY(qint64 startMs MEMBER startMs)
    Q_PROPERTY(qint64 lengthMs MEMBER lengthMs)
public:
    bool operator==(const IntroSkip &) const = default;
    qint64 startMs = 0;
    qint64 lengthMs = 0;
};

struct SubtitleShift
{
    Q_GADGET
    Q_PROPERTY(QString video MEMBER video)
    Q_PROPERTY(qint64 ms MEMBER ms)
public:
    bool operator==(const SubtitleShift &) const = default;
    QString video;
    qint64 ms = 0;
};

/** A subtitle as picked: an internet one by its URL, or one of the file's tracks by language and
 *  label (and position). [video] is the progress key of the movie or episode it was picked on. */
struct SubtitleChoice
{
    Q_GADGET
    Q_PROPERTY(QString video MEMBER video)
    Q_PROPERTY(QString externalUrl MEMBER externalUrl)
    Q_PROPERTY(QString externalId MEMBER externalId)
    Q_PROPERTY(QString language MEMBER language)
    Q_PROPERTY(QString label MEMBER label)
    Q_PROPERTY(QVariant index MEMBER index)
public:
    bool operator==(const SubtitleChoice &) const = default;
    QString video;
    QString externalUrl;
    QString externalId;
    QString language;
    QString label;
    QVariant index;
};

/** Audio/subtitle choice remembered per title (ISO 639-1; subtitle "" is off). Null fields fall back
 *  to the global setting. */
struct TrackPref
{
    Q_GADGET
    Q_PROPERTY(QString audio MEMBER audio)
    Q_PROPERTY(QString subtitle MEMBER subtitle)
    Q_PROPERTY(QVariant subtitleChoice READ choiceVariant WRITE setChoiceVariant)
    Q_PROPERTY(QVariant subtitleDelay READ delayVariant WRITE setDelayVariant)
    Q_PROPERTY(QString secondSubtitle MEMBER secondSubtitle)
    Q_PROPERTY(QVariant intro READ introVariant WRITE setIntroVariant)
public:
    bool operator==(const TrackPref &) const = default;
    QString audio;
    QString subtitle;
    std::optional<SubtitleChoice> subtitleChoice;
    std::optional<SubtitleShift> subtitleDelay;
    QString secondSubtitle;
    std::optional<IntroSkip> intro;

    QVariant choiceVariant() const { return Json::variant(subtitleChoice); }
    void setChoiceVariant(const QVariant &v) { subtitleChoice = Json::optional<SubtitleChoice>(v); }
    QVariant delayVariant() const { return Json::variant(subtitleDelay); }
    void setDelayVariant(const QVariant &v) { subtitleDelay = Json::optional<SubtitleShift>(v); }
    QVariant introVariant() const { return Json::variant(intro); }
    void setIntroVariant(const QVariant &v) { intro = Json::optional<IntroSkip>(v); }
};

struct ProgressData
{
    Q_GADGET
    Q_PROPERTY(QMap<QString, ProgressEntry> entries MEMBER entries)
    Q_PROPERTY(QMap<QString, TrackPref> tracks MEMBER tracks)
public:
    bool operator==(const ProgressData &) const = default;
    QMap<QString, ProgressEntry> entries;
    QMap<QString, TrackPref> tracks;
};

/** Progress of everything watched (progress.json): positions, last sources, per-title track choices. */
class ProgressRepository : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    /** "Continue watching": the newest 20 unfinished titles (one entry per title). */
    Q_PROPERTY(QVariantList continueWatching READ continueWatchingQml NOTIFY changed)
public:
    explicit ProgressRepository(QObject *parent = nullptr);

    /** One entry per title: the most recent unfinished thing, newest first. */
    QList<ProgressEntry> inProgress() const;
    QList<ProgressEntry> continueWatching() const { return inProgress().mid(0, 20); }
    QList<ProgressEntry> forTitle(Media::Type type, int id) const;
    std::optional<ProgressEntry> get(const QString &key) const;
    QList<ProgressEntry> all() const { return m_store.value().entries.values(); }
    const ProgressData &data() const { return m_store.value(); }

    void save(const ProgressEntry &entry);
    /** The newest title left part-way on another device in the last day, if any (Handoff::pick). */
    std::optional<ProgressEntry> handoff() const;
    /** "Not now" on the handoff card: the title stays in Continue watching. */
    void dismissHandoff(const QString &key);
    /** Takes a title out of "Continue watching" without forgetting what was watched: unfinished
     *  entries go back to the start (finished episodes keep their mark). */
    Q_INVOKABLE void dismiss(const QString &type, int id);
    void remove(Media::Type type, int id);
    void removeKey(const QString &key);
    void flush() { m_store.writeNow(); }
    /** From a backup: newer entries win; per-title choices fill in titles that have none. Returns how many changed. */
    int merge(const ProgressData &other);

    std::optional<TrackPref> trackPref(Media::Type type, int id) const;
    void updateTrackPref(Media::Type type, int id, const std::function<void(TrackPref &)> &change);

    QVariantList continueWatchingQml() const;

Q_SIGNALS:
    void changed();

private:
    JsonStore<ProgressData> m_store;
};
