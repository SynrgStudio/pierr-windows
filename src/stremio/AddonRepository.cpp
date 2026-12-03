#include "AddonRepository.h"

#include "Async.h"
#include "Http.h"
#include "Json.h"
#include "Strings.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>

namespace {
const QString kCinemeta = QStringLiteral("https://v3-cinemeta.strem.io");

QVariant stringsOrNull(const QJsonValue &v)
{
    if (!v.isArray()) return {};
    return Json::strings(v);
}
}

QCoro::Task<QByteArray> AddonRepository::getText(QString url, int timeoutMs)
{
    try {
        co_return co_await Http::instance().get(QUrl(url), {}, timeoutMs);
    } catch (const HttpError &e) {
        if (e.code > 0) throw HttpError(e.code, Strings::get("stremio_addon_responded", {e.code}));
        throw HttpError(0, Strings::get("stremio_no_response"));
    }
}

QCoro::Task<QList<SeriesVideo>> AddonRepository::seriesVideos(QString imdb)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (auto it = m_series.constFind(imdb); it != m_series.constEnd() && now - it->first < 30 * 60'000) co_return it->second;
    QStringList bases;
    for (const AddonEntry &a : m_settings->current().addons)
        if (a.supports("meta", "series", imdb)) bases.append(a.baseUrl());
    bases.append(kCinemeta);
    bases.removeDuplicates();
    for (const QString &base : bases) {
        QList<SeriesVideo> videos;
        try {
            const QJsonObject meta = QJsonDocument::fromJson(co_await getText(base + "/meta/series/" + imdb + ".json")).object()["meta"].toObject();
            for (const QJsonValue &v : meta["videos"].toArray()) {
                const QJsonObject o = v.toObject();
                const QString id = Json::str(o["id"]);
                if (id.isNull()) continue;
                SeriesVideo sv;
                sv.id = id;
                if (o["season"].isDouble()) sv.season = o["season"].toInt();
                if (o["episode"].isDouble()) sv.episode = o["episode"].toInt();
                const QDateTime released = QDateTime::fromString(Json::str(o["released"]), Qt::ISODateWithMs);
                if (released.isValid()) sv.released = released.toMSecsSinceEpoch();
                videos.append(sv);
            }
        } catch (...) {
            continue;
        }
        if (videos.isEmpty()) continue;
        std::stable_sort(videos.begin(), videos.end(), [](const SeriesVideo &a, const SeriesVideo &b) {
            const int sa = a.season.value_or(INT_MIN), sb = b.season.value_or(INT_MIN);
            if (sa != sb) return sa < sb;
            const int ea = a.episode.value_or(INT_MIN), eb = b.episode.value_or(INT_MIN);
            if (ea != eb) return ea < eb;
            return a.released.value_or(LLONG_MIN) < b.released.value_or(LLONG_MIN);
        });
        m_series.insert(imdb, {now, videos});
        co_return videos;
    }
    throw HttpError(0, "No episode list found for " + imdb);
}

QString AddonRepository::normalizeUrl(const QString &raw)
{
    QString url = raw.trimmed();
    if (url.startsWith(QLatin1String("stremio://"))) url = "https://" + url.mid(10);
    if (!url.startsWith(QLatin1String("http://")) && !url.startsWith(QLatin1String("https://"))) url = "https://" + url;
    if (!url.section('?', 0, 0).endsWith(QLatin1String("/manifest.json"))) {
        while (url.endsWith('/')) url.chop(1);
        url += "/manifest.json";
    }
    return url;
}

QCoro::Task<AddonEntry> AddonRepository::fetchManifest(QString rawUrl)
{
    const QString url = normalizeUrl(rawUrl);
    const QJsonObject manifest = QJsonDocument::fromJson(co_await getText(url, 15'000)).object();
    co_return parseManifest(url, manifest);
}

AddonEntry AddonRepository::parseManifest(const QString &transportUrl, const QJsonObject &manifest)
{
    AddonEntry entry;
    entry.transportUrl = transportUrl;
    entry.id = Json::str(manifest["id"], transportUrl);
    entry.name = Json::str(manifest["name"], QStringLiteral("Addon"));
    entry.logo = Json::str(manifest["logo"]);
    entry.types = Json::strings(manifest["types"]);
    entry.idPrefixes = stringsOrNull(manifest["idPrefixes"]);
    for (const QJsonValue &r : manifest["resources"].toArray()) {
        if (r.isString()) entry.resources.append({r.toString(), {}, {}});
        else if (r.isObject() && r.toObject()["name"].isString()) {
            const QJsonObject o = r.toObject();
            entry.resources.append({o["name"].toString(), stringsOrNull(o["types"]), stringsOrNull(o["idPrefixes"])});
        }
    }
    return entry;
}

QCoro::Task<void> AddonRepository::seedDefaultsIfNeeded()
{
    if (m_settings->current().addonsSeeded) co_return;
    std::optional<AddonEntry> seeded;
    try {
        seeded = co_await fetchManifest(OpenSubtitles);
    } catch (...) {
    }
    if (!seeded) co_return;
    m_settings->update([&](Settings &s) {
        if (s.addonsSeeded) return;
        if (std::none_of(s.addons.begin(), s.addons.end(), [&](const AddonEntry &a) { return a.id == seeded->id; })) s.addons.append(*seeded);
        s.addonsSeeded = true;
    });
}

void AddonRepository::streams(QString type, QString id, std::function<void(const AddonStreams &)> update, std::function<void()> done, std::shared_ptr<bool> cancelled)
{
    QList<AddonEntry> addons;
    for (const AddonEntry &a : m_settings->current().addons)
        if (a.enabled && a.supports("stream", type, id)) addons.append(a);
    for (const AddonEntry &a : addons) update({a, AddonStreams::State::Loading, {}, {}});
    if (addons.isEmpty()) {
        done();
        return;
    }
    auto remaining = std::make_shared<int>(int(addons.size()));
    for (const AddonEntry &addon : addons) {
        Async::launch([addon, type, id, update, done, cancelled, remaining]() -> QCoro::Task<void> {
            AddonStreams result{addon, AddonStreams::State::Loaded, {}, {}};
            try {
                const QByteArray body = co_await getText(addon.baseUrl() + "/stream/" + type + "/" + id + ".json");
                const QJsonArray streams = QJsonDocument::fromJson(body).object()["streams"].toArray();
                for (int i = 0; i < streams.size(); ++i)
                    if (auto o = StreamParser::parse(addon.name, i, streams[i].toObject())) result.streams.append(*o);
                StreamParser::sort(result.streams);
            } catch (const HttpError &e) {
                result.state = AddonStreams::State::Failed;
                result.message = e.text;
            } catch (...) {
                result.state = AddonStreams::State::Failed;
                result.message = Strings::get("stremio_no_response");
            }
            if (*cancelled) co_return;
            update(result);
            if (--*remaining == 0) done();
        });
    }
}

QCoro::Task<QList<StremioSubtitle>> AddonRepository::subtitles(QString type, QString id, QString extra)
{
    std::vector<QCoro::Task<QByteArray>> requests;
    for (const AddonEntry &a : m_settings->current().addons) {
        if (!a.enabled || !a.supports("subtitles", type, id)) continue;
        const QString path = extra.isEmpty() ? a.baseUrl() + "/subtitles/" + type + "/" + id + ".json"
                                             : a.baseUrl() + "/subtitles/" + type + "/" + id + "/" + extra + ".json";
        requests.push_back(Async::orDefault(getText(path, 12'000)));
    }
    QList<StremioSubtitle> out;
    for (auto &r : requests) {
        const QByteArray body = co_await r;
        for (const QJsonValue &v : QJsonDocument::fromJson(body).object()["subtitles"].toArray()) {
            const QJsonObject o = v.toObject();
            const QString url = Json::str(o["url"]);
            if (!url.isEmpty()) out.append({Json::str(o["id"]), url, Json::str(o["lang"])});
        }
    }
    co_return out;
}
