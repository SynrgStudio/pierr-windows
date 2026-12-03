#pragma once

#include "JsonStore.h"

#include <QMap>
#include <QObject>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <optional>

/** Where a chapter is read in, and how far: one per chapter (or issue, or volume) opened. */
struct ReadingProgress
{
    Q_GADGET
    Q_PROPERTY(QString key MEMBER key)
    Q_PROPERTY(QString series MEMBER series)
    Q_PROPERTY(QString seriesTitle MEMBER seriesTitle)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(QString cover MEMBER cover)
    Q_PROPERTY(int page MEMBER page)
    Q_PROPERTY(int pages MEMBER pages)
    Q_PROPERTY(double offset MEMBER offset)
    Q_PROPERTY(bool read MEMBER read)
    Q_PROPERTY(bool dismissed MEMBER dismissed)
    Q_PROPERTY(qint64 updatedAt MEMBER updatedAt)
    Q_PROPERTY(QVariantMap source MEMBER source)
public:
    bool operator==(const ReadingProgress &) const = default;
    /** The chapter: "file:<path>" for one on disk, "<server>:<id>" for one from a server. */
    QString key;
    /** Its series ("folder:<path>", or the chapter's own key when it stands alone). */
    QString series;
    QString seriesTitle;
    QString title;
    /** An image URL for the card. */
    QString cover;
    /** The page on screen (0-based) and how far into it, 0 to 1 (scrolling a long strip). */
    int page = 0;
    int pages = 0;
    double offset = 0;
    /** Got to the last page, or marked as read. */
    bool read = false;
    /** Taken out of "Continue reading" (reading it again puts it back). */
    bool dismissed = false;
    qint64 updatedAt = 0;
    /** How to open the chapter again (the reader's request for it). */
    QVariantMap source;
};

/** A catalog server the user added: OPDS (Komga, Kavita, Calibre-Web…) or Suwayomi. */
struct ReaderServer
{
    Q_GADGET
    Q_PROPERTY(QString id MEMBER id)
    Q_PROPERTY(QString kind MEMBER kind)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString url MEMBER url)
    Q_PROPERTY(QString user MEMBER user)
    Q_PROPERTY(QString password MEMBER password)
public:
    bool operator==(const ReaderServer &) const = default;
    QString id;
    /** "opds" or "suwayomi". */
    QString kind = QStringLiteral("opds");
    QString name;
    /** The catalog's root (OPDS) or the server's address (Suwayomi). */
    QString url;
    QString user;
    QString password;
};

/** A series on a catalog server the user follows: its new chapters are looked for now and then. */
struct FollowedSeries
{
    Q_GADGET
    Q_PROPERTY(QString key MEMBER key)
    Q_PROPERTY(QString serverId MEMBER serverId)
    Q_PROPERTY(QString url MEMBER url)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(QString cover MEMBER cover)
    Q_PROPERTY(QStringList known MEMBER known)
    Q_PROPERTY(bool primed MEMBER primed)
    Q_PROPERTY(int fresh MEMBER fresh)
    Q_PROPERTY(qint64 checkedAt MEMBER checkedAt)
    Q_PROPERTY(qint64 followedAt MEMBER followedAt)
public:
    bool operator==(const FollowedSeries &) const = default;
    /** The series' key, as its reading progress has it ("opds:<server>:<feed url>"). */
    QString key;
    QString serverId;
    /** Its chapters' feed. */
    QString url;
    QString title;
    /** The cover's address on the server. */
    QString cover;
    /** The chapters seen so far (their ids). */
    QStringList known;
    /** [known] holds every chapter: the first check fills it without calling them new. */
    bool primed = false;
    /** New chapters the user hasn't looked at yet. */
    int fresh = 0;
    qint64 checkedAt = 0;
    qint64 followedAt = 0;
};

/** A series of the reader matched with its AniList entry. */
struct TrackedSeries
{
    Q_GADGET
    Q_PROPERTY(QString series MEMBER series)
    Q_PROPERTY(int mediaId MEMBER mediaId)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(QString cover MEMBER cover)
    Q_PROPERTY(int progress MEMBER progress)
public:
    bool operator==(const TrackedSeries &) const = default;
    /** The series' key in the reader. */
    QString series;
    int mediaId = 0;
    QString title;
    QString cover;
    /** The chapters read, as AniList last had it. */
    int progress = 0;
};

struct ReaderData
{
    Q_GADGET
    Q_PROPERTY(QStringList folders MEMBER folders)
    Q_PROPERTY(QMap<QString, ReadingProgress> progress MEMBER progress)
    Q_PROPERTY(QVariantMap modes MEMBER modes)
    Q_PROPERTY(int columnWidth MEMBER columnWidth)
    Q_PROPERTY(QList<ReaderServer> servers MEMBER servers)
    Q_PROPERTY(QList<FollowedSeries> follows MEMBER follows)
    Q_PROPERTY(QList<TrackedSeries> tracks MEMBER tracks)
public:
    bool operator==(const ReaderData &) const = default;
    /** The folders the library is made of. */
    QStringList folders;
    QMap<QString, ReadingProgress> progress;
    /** Reading mode chosen for a series: "vertical", "ltr", "rtl" or "double" (absent: automatic). */
    QVariantMap modes;
    /** Width of the column of a long strip, in pixels (vertical reading). */
    int columnWidth = 820;
    QList<ReaderServer> servers;
    QList<FollowedSeries> follows;
    QList<TrackedSeries> tracks;
};

/** The reader's data (reader.json): the library's folders, what was read and how. */
class ReadingRepository : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QStringList folders READ folders NOTIFY changed)
    /** "Continue reading": the newest chapter of each series, unfinished or with a next one to read. */
    Q_PROPERTY(QVariantList continueReading READ continueReadingQml NOTIFY changed)
    Q_PROPERTY(int columnWidth READ columnWidth WRITE setColumnWidth NOTIFY changed)
    /** The servers, without their passwords: {id, kind, name, url, user}. */
    Q_PROPERTY(QVariantList servers READ serversQml NOTIFY changed)
    /** The series followed: {key, serverId, serverName, url, title, cover (for QML), fresh}, the
     *  ones with new chapters first. */
    Q_PROPERTY(QVariantList follows READ followsQml NOTIFY changed)
public:
    explicit ReadingRepository(QObject *parent = nullptr);

    QStringList folders() const { return m_store.value().folders; }
    Q_INVOKABLE void addFolder(const QString &path);
    Q_INVOKABLE void removeFolder(const QString &path);
    /** Windows' folder dialog; the folder chosen joins the library. */
    Q_INVOKABLE void chooseFolder();

    std::optional<ReadingProgress> get(const QString &key) const;
    /** The progress of a chapter, for QML: an empty map if it was never opened. */
    Q_INVOKABLE QVariantMap progressOf(const QString &key) const;
    void save(const ReadingProgress &progress);
    Q_INVOKABLE void setRead(const QVariantMap &chapter, bool read);
    /** Takes a series out of "Continue reading" (its chapters stay as they are). */
    Q_INVOKABLE void dismiss(const QString &series);
    QList<ReadingProgress> continueReading() const;
    QVariantList continueReadingQml() const;

    Q_INVOKABLE QString modeOf(const QString &series) const { return m_store.value().modes.value(series).toString(); }
    Q_INVOKABLE void setMode(const QString &series, const QString &mode);
    int columnWidth() const { return m_store.value().columnWidth; }
    void setColumnWidth(int width);
    void flush() { m_store.writeNow(); }

    QVariantList serversQml() const;
    std::optional<ReaderServer> server(const QString &id) const;
    /** Adds a server ({kind, name, url, user, password}) and returns its id. */
    Q_INVOKABLE QString addServer(const QVariantMap &server);
    Q_INVOKABLE void removeServer(const QString &id);

    const QList<FollowedSeries> &follows() const { return m_store.value().follows; }
    QVariantList followsQml() const;
    Q_INVOKABLE bool isFollowed(const QString &key) const;
    void follow(const FollowedSeries &series);
    Q_INVOKABLE void unfollow(const QString &key);
    /** The series' page was opened: its new chapters aren't new any more. */
    Q_INVOKABLE void markSeen(const QString &key);
    /** A check found [chapters] (ids) in [key]; returns how many are new since the last one. */
    int updateChapters(const QString &key, const QStringList &chapters);

    std::optional<TrackedSeries> trackOf(const QString &series) const;
    void setTrack(const TrackedSeries &track);
    void removeTrack(const QString &series);
    /** The Suwayomi running on this computer, at [url] (SuwayomiEngine), as the server "local". */
    void setLocalServer(const QString &url);
    /** The Authorization header for a server's requests (HTTP Basic), or nothing. */
    QList<QPair<QByteArray, QByteArray>> authHeaders(const QString &serverId) const;

Q_SIGNALS:
    void changed();
    /** A chapter got to its end (or was marked read). */
    void chapterFinished(const ReadingProgress &progress);

private:
    JsonStore<ReaderData> m_store;
};
