#include "Progress.h"

#include "Handoff.h"
#include "Registry.h"

#include <QDateTime>
#include <QFileInfo>
#include <QUrl>

#include <algorithm>

PIERR_REGISTER(Json::registerGadget<ProgressEntry>(); Json::registerGadget<TrackPref>(); Json::registerGadget<SavedStream>());

bool SavedStream::playable(bool torrents) const
{
    if (url.isEmpty()) return !infoHash.isEmpty() && torrents;
    if (!url.startsWith(QLatin1String("file://"))) return true;
    return QFileInfo(url.mid(7)).isFile() || QFileInfo(QUrl(url).toLocalFile()).isFile();
}

QString ProgressEntry::makeKey(Media::Type type, int id, QVariant season, QVariant episode)
{
    if (type == Media::Type::Tv && season.isValid() && episode.isValid())
        return QStringLiteral("tv:%1:%2:%3").arg(id).arg(season.toInt()).arg(episode.toInt());
    return Media::tmdb(type) + ":" + QString::number(id);
}

ProgressRepository::ProgressRepository(QObject *parent) : QObject(parent), m_store(QStringLiteral("progress.json"))
{
    connect(&m_store, &StoreBase::changed, this, &ProgressRepository::changed);
}

QList<ProgressEntry> ProgressRepository::inProgress() const
{
    QMap<QString, ProgressEntry> newest;
    for (const ProgressEntry &e : m_store.value().entries) {
        if (e.durationMs <= 0 || e.fraction() <= 0.01 || e.finished()) continue;
        const QString title = Media::tmdb(e.type) + ":" + QString::number(e.tmdbId);
        auto it = newest.find(title);
        if (it == newest.end() || e.updatedAt > it->updatedAt) newest.insert(title, e);
    }
    QList<ProgressEntry> out = newest.values();
    std::sort(out.begin(), out.end(), [](const ProgressEntry &a, const ProgressEntry &b) { return a.updatedAt > b.updatedAt; });
    return out;
}

QList<ProgressEntry> ProgressRepository::forTitle(Media::Type type, int id) const
{
    QList<ProgressEntry> out;
    for (const ProgressEntry &e : m_store.value().entries)
        if (e.type == type && e.tmdbId == id) out.append(e);
    return out;
}

std::optional<ProgressEntry> ProgressRepository::get(const QString &key) const
{
    const auto &entries = m_store.value().entries;
    auto it = entries.constFind(key);
    if (it == entries.constEnd()) return std::nullopt;
    return *it;
}

void ProgressRepository::save(const ProgressEntry &entry)
{
    m_store.update([&](ProgressData &d) { d.entries.insert(entry.key, entry); });
}

std::optional<ProgressEntry> ProgressRepository::handoff() const
{
    return Handoff::pick(m_store.value().entries.values(), QDateTime::currentMSecsSinceEpoch());
}

void ProgressRepository::dismissHandoff(const QString &key)
{
    if (!get(key)) return;
    m_store.update([&](ProgressData &d) { d.entries[key].elsewhere = false; });
}

void ProgressRepository::dismiss(const QString &type, int id)
{
    const Media::Type t = Media::fromName(type);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    m_store.update([&](ProgressData &d) {
        for (ProgressEntry &e : d.entries)
            if (e.type == t && e.tmdbId == id && !e.finished() && e.positionMs > 0) {
                e.positionMs = 0;
                e.updatedAt = now;
            }
    });
}

void ProgressRepository::remove(Media::Type type, int id)
{
    m_store.update([&](ProgressData &d) {
        for (auto it = d.entries.begin(); it != d.entries.end();)
            it = it->type == type && it->tmdbId == id ? d.entries.erase(it) : std::next(it);
    });
}

void ProgressRepository::removeKey(const QString &key)
{
    m_store.update([&](ProgressData &d) { d.entries.remove(key); });
}

int ProgressRepository::merge(const ProgressData &other)
{
    int changed = 0;
    m_store.update([&](ProgressData &d) {
        for (auto it = other.entries.begin(); it != other.entries.end(); ++it) {
            auto mine = d.entries.find(it.key());
            if (mine == d.entries.end() || it->updatedAt > mine->updatedAt) {
                ProgressEntry entry = it.value();
                // A backup without the source keeps the one known here: "Continue" plays it again.
                if (!entry.lastStream && mine != d.entries.end()) entry.lastStream = mine->lastStream;
                d.entries.insert(it.key(), entry);
                ++changed;
            }
        }
        for (auto it = other.tracks.begin(); it != other.tracks.end(); ++it)
            if (!d.tracks.contains(it.key())) d.tracks.insert(it.key(), it.value());
    });
    m_store.writeNow();
    return changed;
}

std::optional<TrackPref> ProgressRepository::trackPref(Media::Type type, int id) const
{
    const auto &tracks = m_store.value().tracks;
    auto it = tracks.constFind(Media::tmdb(type) + ":" + QString::number(id));
    if (it == tracks.constEnd()) return std::nullopt;
    return *it;
}

void ProgressRepository::updateTrackPref(Media::Type type, int id, const std::function<void(TrackPref &)> &change)
{
    m_store.update([&](ProgressData &d) { change(d.tracks[Media::tmdb(type) + ":" + QString::number(id)]); });
}

QVariantList ProgressRepository::continueWatchingQml() const { return Json::toList(continueWatching()); }
