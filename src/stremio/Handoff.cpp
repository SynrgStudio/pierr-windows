#include "Handoff.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>

#include <algorithm>

bool Handoff::remoteIsNewer(const std::optional<ProgressEntry> &local, qint64 watchedAt, qint64 skewMs)
{
    return !local || local->updatedAt < watchedAt - skewMs;
}

void Handoff::takeRemote(ProgressEntry &entry, qint64 timeOffset, qint64 duration, qint64 watchedAt)
{
    entry.positionMs = timeOffset;
    entry.durationMs = duration;
    entry.updatedAt = watchedAt;
    // Newer than anything played here: it was left on another device.
    entry.elsewhere = timeOffset > 0;
}

std::optional<ProgressEntry> Handoff::pick(const QList<ProgressEntry> &entries, qint64 now)
{
    std::optional<ProgressEntry> best;
    for (const ProgressEntry &e : entries) {
        if (!e.elsewhere || e.positionMs <= 0 || e.finished() || now - e.updatedAt >= WindowMs) continue;
        if (!best || e.updatedAt > best->updatedAt) best = e;
    }
    return best;
}

std::optional<qint64> Handoff::newestChange(const QJsonValue &result)
{
    std::optional<qint64> newest;
    for (const QJsonValue &row : result.toArray()) {
        const QJsonValue time = row.toArray().at(1);
        std::optional<qint64> ms;
        if (time.isDouble()) ms = qint64(time.toDouble());
        else if (time.isString()) {
            const QDateTime t = QDateTime::fromString(time.toString(), Qt::ISODateWithMs);
            if (t.isValid()) ms = t.toMSecsSinceEpoch();
        }
        if (ms && (!newest || *ms > *newest)) newest = ms;
    }
    return newest;
}

QString Handoff::clock(qint64 ms)
{
    const qint64 s = std::max<qint64>(0, ms / 1000);
    const qint64 h = s / 3600, m = s % 3600 / 60, sec = s % 60;
    const auto two = [](qint64 n) { return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0')); };
    return h > 0 ? QStringLiteral("%1:%2:%3").arg(h).arg(two(m), two(sec)) : QStringLiteral("%1:%2").arg(m).arg(two(sec));
}

namespace SharedStream {
namespace {
// SavedStream as the Android app writes it (kotlinx): empty fields left out.
QJsonObject toJson(const SavedStream &s)
{
    QJsonObject o;
    auto text = [&](const char *name, const QString &v) { if (!v.isEmpty()) o.insert(name, v); };
    text("url", s.url);
    text("infoHash", s.infoHash);
    if (s.fileIdx.isValid()) o.insert("fileIdx", s.fileIdx.toInt());
    if (!s.trackers.isEmpty()) o.insert("trackers", QJsonArray::fromStringList(s.trackers));
    text("filename", s.filename);
    if (!s.headers.isEmpty()) o.insert("headers", QJsonObject::fromVariantMap(s.headers));
    text("addonName", s.addonName);
    text("label", s.label);
    text("bingeGroup", s.bingeGroup);
    return o;
}

SavedStream fromJson(const QJsonObject &o)
{
    SavedStream s;
    s.url = o["url"].toString();
    s.infoHash = o["infoHash"].toString();
    if (o["fileIdx"].isDouble()) s.fileIdx = o["fileIdx"].toInt();
    for (const QJsonValue &t : o["trackers"].toArray()) s.trackers.append(t.toString());
    s.filename = o["filename"].toString();
    s.headers = o["headers"].toObject().toVariantMap();
    s.addonName = o["addonName"].toString();
    s.label = o["label"].toString();
    s.bingeGroup = o["bingeGroup"].toString();
    return s;
}
}

bool shareable(const std::optional<SavedStream> &stream)
{
    if (!stream) return false;
    const QString &url = stream->url;
    if (url.startsWith(QLatin1String("file:")) || url.startsWith(QLatin1String("content:"))) return false;
    return !url.isEmpty() || !stream->infoHash.isEmpty();
}

QJsonObject item(const QString &imdb, const QString &videoId, const SavedStream &stream, const QString &nowIso)
{
    const QJsonObject payload{{"v", 1}, {"video", videoId}, {"stream", toJson(stream)}};
    return QJsonObject{
        {"_id", Prefix + imdb},
        {"name", QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact))},
        {"type", "other"},
        {"poster", ""},
        {"posterShape", "poster"},
        {"removed", true},
        {"temp", false},
        {"_ctime", nowIso},
        {"_mtime", nowIso},
        {"state", QJsonObject{{"lastWatched", nowIso}, {"timeWatched", 0}, {"timeOffset", 0}, {"overallTimeWatched", 0},
                              {"timesWatched", 0}, {"flaggedWatched", 0}, {"duration", 0}, {"noNotif", true}}},
    };
}

QHash<QString, QPair<QString, SavedStream>> read(const QList<QJsonObject> &items)
{
    QHash<QString, QPair<QString, SavedStream>> out;
    for (const QJsonObject &o : items) {
        const QString id = o["_id"].toString();
        if (!id.startsWith(Prefix)) continue;
        const QJsonObject payload = QJsonDocument::fromJson(o["name"].toString().toUtf8()).object();
        const QString video = payload["video"].toString();
        if (video.isEmpty() || !payload["stream"].isObject()) continue;
        out.insert(id.mid(Prefix.size()), {video, fromJson(payload["stream"].toObject())});
    }
    return out;
}
}
