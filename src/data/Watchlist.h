#pragma once

#include "JsonStore.h"
#include "Models.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

/** [imdbId] links the entry to the Stremio library, which keys titles by IMDb id. */
struct WatchlistEntry
{
    Q_GADGET
    Q_PROPERTY(MediaItem item MEMBER item)
    Q_PROPERTY(qint64 addedAt MEMBER addedAt)
    Q_PROPERTY(QString imdbId MEMBER imdbId)
public:
    bool operator==(const WatchlistEntry &) const = default;
    MediaItem item;
    qint64 addedAt = 0;
    QString imdbId;
};

struct WatchlistData
{
    Q_GADGET
    Q_PROPERTY(QList<WatchlistEntry> entries MEMBER entries)
public:
    bool operator==(const WatchlistData &) const = default;
    QList<WatchlistEntry> entries;
};

/** "My list" (watchlist.json). */
class WatchlistRepository : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    /** Newest first. */
    Q_PROPERTY(QVariantList items READ itemsQml NOTIFY changed)
public:
    explicit WatchlistRepository(QObject *parent = nullptr);

    QList<MediaItem> items() const;
    const QList<WatchlistEntry> &entries() const { return m_store.value().entries; }
    bool contains(Media::Type type, int id) const;
    Q_INVOKABLE bool contains(const QString &type, int id) const { return contains(Media::fromName(type), id); }
    /** Adds or removes the title; true if it is in the list afterwards. */
    bool toggle(const MediaItem &item, const QString &imdbId);
    void add(const WatchlistEntry &entry);
    void remove(Media::Type type, int id);
    void setImdbId(Media::Type type, int id, const QString &imdbId);

    QVariantList itemsQml() const;

Q_SIGNALS:
    void changed();

private:
    JsonStore<WatchlistData> m_store;
};
