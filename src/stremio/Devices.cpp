#include "Devices.h"

#include "Handoff.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QTimeZone>

#include <algorithm>

namespace Devices {
namespace {
QString idOf(const QJsonObject &o) { return o["_id"].isString() ? o["_id"].toString() : QString(); }

QJsonObject payload(const QJsonObject &o)
{
    if (!o["name"].isString()) return {};
    return QJsonDocument::fromJson(o["name"].toString().toUtf8()).object();
}

QString compact(const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

/** A library item Stremio keeps but its clients don't show, holding [name]. */
QJsonObject hidden(const QString &id, const QString &name, qint64 now)
{
    const QString iso = QDateTime::fromMSecsSinceEpoch(now, QTimeZone::UTC).toString(Qt::ISODateWithMs);
    return QJsonObject{
        {"_id", id},
        {"name", name},
        {"type", "other"},
        {"poster", ""},
        {"posterShape", "poster"},
        {"removed", true},
        {"temp", false},
        {"_ctime", iso},
        {"_mtime", iso},
        {"state", QJsonObject{{"lastWatched", iso}, {"timeWatched", 0}, {"timeOffset", 0}, {"overallTimeWatched", 0},
                              {"timesWatched", 0}, {"flaggedWatched", 0}, {"duration", 0}, {"noNotif", true}}},
    };
}
}

QHash<QString, Card> cards(const QList<QJsonObject> &items)
{
    QHash<QString, Card> out;
    for (const QJsonObject &o : items) {
        const QString id = idOf(o);
        if (!id.startsWith(DevicePrefix)) continue;
        const QJsonObject p = payload(o);
        if (p.isEmpty()) continue;
        out.insert(id.mid(DevicePrefix.size()),
            Card{p["name"].toString(), p["platform"].toString(), qint64(p["seen"].toDouble()), p["accepts"].toBool(true)});
    }
    return out;
}

QList<Device> others(const QHash<QString, Card> &cards, const QString &me, qint64 now)
{
    QList<Device> all;
    for (auto it = cards.begin(); it != cards.end(); ++it) {
        const Card &c = it.value();
        if (it.key() == me || !c.accepts || c.name.trimmed().isEmpty() || now - c.seen >= ShownMs) continue;
        all.append(Device{it.key(), c.name, c.platform, c.seen});
    }
    std::sort(all.begin(), all.end(), [](const Device &a, const Device &b) { return a.seen > b.seen; });
    QList<Device> out;
    for (const Device &d : all)
        if (std::none_of(out.begin(), out.end(), [&](const Device &o) { return o.platform == d.platform && o.name == d.name; })) out.append(d);
    return out;
}

QList<QPair<QString, Sent>> pending(const QList<QJsonObject> &items, const QString &me, qint64 now)
{
    QList<QPair<QString, Sent>> out;
    const QString prefix = SendPrefix + me + ":";
    for (const QJsonObject &o : items) {
        const QString id = idOf(o);
        if (!id.startsWith(prefix)) continue;
        const QJsonObject p = payload(o);
        if (p.isEmpty() || !p["stream"].isObject() || !p["tmdbId"].isDouble()) continue;
        Sent s;
        s.from = p["from"].toString();
        s.at = qint64(p["at"].toDouble());
        s.done = p["done"].toBool();
        s.type = p["type"].toString();
        s.tmdbId = p["tmdbId"].toInt();
        s.imdbId = p["imdbId"].toString();
        if (p["season"].isDouble()) s.season = p["season"].toInt();
        if (p["episode"].isDouble()) s.episode = p["episode"].toInt();
        s.title = p["title"].toString();
        s.episodeTitle = p["episodeTitle"].toString();
        s.poster = p["poster"].toString();
        s.backdrop = p["backdrop"].toString();
        s.still = p["still"].toString();
        s.stream = SharedStream::fromJson(p["stream"].toObject());
        if (s.done || now - s.at > SendWindowMs) continue;
        out.append({id, s});
    }
    return out;
}

QJsonObject cardItem(const QString &id, const Card &card, qint64 now)
{
    const QJsonObject p{{"v", 1}, {"name", card.name}, {"platform", card.platform}, {"seen", double(card.seen)}, {"accepts", card.accepts}};
    return hidden(DevicePrefix + id, compact(p), now);
}

QJsonObject sendItem(const QString &itemId, const Sent &s, qint64 now)
{
    // As the Android app writes it (kotlinx): absent values left out.
    QJsonObject p{{"v", 1}, {"from", s.from}, {"at", double(s.at)}, {"done", s.done}, {"type", s.type}, {"tmdbId", s.tmdbId}, {"title", s.title}};
    auto text = [&](const char *name, const QString &v) { if (!v.isEmpty()) p.insert(name, v); };
    text("imdbId", s.imdbId);
    if (s.season.isValid()) p.insert("season", s.season.toInt());
    if (s.episode.isValid()) p.insert("episode", s.episode.toInt());
    text("episodeTitle", s.episodeTitle);
    text("poster", s.poster);
    text("backdrop", s.backdrop);
    text("still", s.still);
    p.insert("stream", SharedStream::toJson(s.stream));
    return hidden(itemId, compact(p), now);
}

bool sameSource(const SavedStream &a, const SavedStream &b)
{
    if (!a.infoHash.isEmpty() || !b.infoHash.isEmpty())
        return a.infoHash.compare(b.infoHash, Qt::CaseInsensitive) == 0 && a.fileIdx == b.fileIdx;
    return a.url == b.url;
}
}
