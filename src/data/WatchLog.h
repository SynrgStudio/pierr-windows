#pragma once

#include "JsonStore.h"
#include "Models.h"

#include <QObject>
#include <QVariantMap>

/** Time spent on one title, for the stats' "most watched". */
struct TitleTime
{
    Q_GADGET
    Q_PROPERTY(Media::Type type MEMBER type)
    Q_PROPERTY(int tmdbId MEMBER tmdbId)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(QString poster MEMBER poster)
    Q_PROPERTY(qint64 seconds MEMBER seconds)
    Q_PROPERTY(qint64 lastAt MEMBER lastAt)
public:
    bool operator==(const TitleTime &) const = default;
    Media::Type type = Media::Type::Movie;
    int tmdbId = 0;
    QString title;
    QString poster;
    qint64 seconds = 0;
    qint64 lastAt = 0;
};

/** How long the player actually played: seconds per day (ISO date) and per title (watchlog.json). */
struct WatchLog
{
    Q_GADGET
    Q_PROPERTY(QVariantMap days MEMBER days)
    Q_PROPERTY(QMap<QString, TitleTime> titles MEMBER titles)
public:
    bool operator==(const WatchLog &) const = default;
    /** ISO date -> seconds */
    QVariantMap days;
    QMap<QString, TitleTime> titles;
};

class WatchLogRepository : public QObject
{
    Q_OBJECT
public:
    explicit WatchLogRepository(QObject *parent = nullptr);

    const WatchLog &value() const { return m_store.value(); }
    void add(Media::Type type, int tmdbId, const QString &title, const QString &poster, qint64 seconds);
    /** From a backup: the larger count wins, so restoring onto the same computer doesn't double anything. */
    void merge(const WatchLog &other);

Q_SIGNALS:
    void changed();

private:
    JsonStore<WatchLog> m_store;
};
