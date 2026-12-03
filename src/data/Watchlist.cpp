#include "Watchlist.h"

#include "Registry.h"

#include <QDateTime>

#include <algorithm>

PIERR_REGISTER(Json::registerGadget<WatchlistEntry>());

WatchlistRepository::WatchlistRepository(QObject *parent) : QObject(parent), m_store(QStringLiteral("watchlist.json"))
{
    connect(&m_store, &StoreBase::changed, this, &WatchlistRepository::changed);
}

QList<MediaItem> WatchlistRepository::items() const
{
    QList<WatchlistEntry> sorted = m_store.value().entries;
    std::stable_sort(sorted.begin(), sorted.end(), [](const WatchlistEntry &a, const WatchlistEntry &b) { return a.addedAt > b.addedAt; });
    QList<MediaItem> out;
    for (const WatchlistEntry &e : sorted) out.append(e.item);
    return out;
}

bool WatchlistRepository::contains(Media::Type type, int id) const
{
    const auto &entries = m_store.value().entries;
    return std::any_of(entries.begin(), entries.end(), [&](const WatchlistEntry &e) { return e.item.type == type && e.item.id == id; });
}

bool WatchlistRepository::toggle(const MediaItem &item, const QString &imdbId)
{
    const bool exists = contains(item.type, item.id);
    m_store.update([&](WatchlistData &d) {
        if (exists) d.entries.removeIf([&](const WatchlistEntry &e) { return e.item.type == item.type && e.item.id == item.id; });
        else d.entries.append({item, QDateTime::currentMSecsSinceEpoch(), imdbId});
    });
    return !exists;
}

void WatchlistRepository::add(const WatchlistEntry &entry)
{
    if (contains(entry.item.type, entry.item.id)) return;
    m_store.update([&](WatchlistData &d) { d.entries.append(entry); });
}

void WatchlistRepository::remove(Media::Type type, int id)
{
    m_store.update([&](WatchlistData &d) { d.entries.removeIf([&](const WatchlistEntry &e) { return e.item.type == type && e.item.id == id; }); });
}

void WatchlistRepository::setImdbId(Media::Type type, int id, const QString &imdbId)
{
    m_store.update([&](WatchlistData &d) {
        for (WatchlistEntry &e : d.entries)
            if (e.item.type == type && e.item.id == id) e.imdbId = imdbId;
    });
}

QVariantList WatchlistRepository::itemsQml() const { return Json::toList(items()); }
