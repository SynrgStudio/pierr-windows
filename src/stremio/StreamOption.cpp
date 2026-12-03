#include "StreamOption.h"

#include "Json.h"
#include "Registry.h"
#include "Settings.h"
#include "Strings.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

PIERR_REGISTER(Json::registerGadget<StreamOption>());

namespace {
using RX = QRegularExpression;
const RX::PatternOptions I = RX::CaseInsensitiveOption | RX::UseUnicodePropertiesOption;

const RX uhd(R"(\b(2160p|4k|uhd)\b)", I);
const RX fhd(R"(\b1080p\b)", I);
const RX hd(R"(\b720p\b)", I);
const RX sd(R"(\b(576p|480p|360p|sd|dvdrip)\b)", I);
const RX sizeRx(R"((\d+(?:[.,]\d+)?)\s*(TB|GB|MB)\b)", I);
const RX seedsRx(QStringLiteral("👤\\s*(\\d+)"));
const RX sourceRx(QStringLiteral("⚙️?\\s*([^\\n]+)"));
const RX flagRx(QStringLiteral("[\\x{1F1E6}-\\x{1F1FF}]{2}"));
const RX cachedTag(QStringLiteral("\\[(RD|AD|PM|TB|DL|ED|OC|PD|EN)\\+]|⚡"), RX::CaseInsensitiveOption);
const RX emojiLine(QStringLiteral("^(👤|💾|⚙|🌐|🔗|📦|⏳|🎞|🔊|🗣)"));

const QList<QPair<QString, RX>> tagRules = {
    {"DV", RX(R"(\b(DV|DoVi|dolby[ ._-]?vision)\b)", I)},
    {"HDR", RX(R"(\bHDR(10\+?)?\b)", I)},
    {"HEVC", RX(R"(\b(x[ ._]?265|hevc|h[ ._]?265)\b)", I)},
    {"AV1", RX(R"(\bAV1\b)", I)},
    {"10bit", RX(R"(\b10[ ._-]?bit\b)", I)},
    {"Atmos", RX(R"(\batmos\b)", I)},
    {"REMUX", RX(R"(\bremux\b)", I)},
    {"BluRay", RX(R"(\b(blu[ ._-]?ray|bdrip|brrip)\b)", I)},
    {"WEB", RX(R"(\bweb[ ._-]?(dl|rip)?\b)", I)},
    {"Multi", RX(R"(\b(multi|dual)[ ._-]?(audio)?\b)", I)},
    {"CAM", RX(R"(\b(cam|hdcam|telesync|hdts)\b)", I)},
};

QString blankToNull(const QString &s) { return s.trimmed().isEmpty() ? QString() : s; }
}

QString StreamParser::formatBytes(qint64 bytes)
{
    const double gb = bytes / 1073741824.0;
    if (gb >= 1) return QString::number(gb, 'f', 1) + " GB";
    return QString::number(bytes / 1048576.0, 'f', 0) + " MB";
}

std::optional<StreamOption> StreamParser::parse(const QString &addonName, int index, const QJsonObject &s)
{
    const QString url = blankToNull(Json::str(s["url"]));
    const QString infoHash = blankToNull(Json::str(s["infoHash"]));
    const QString externalUrl = blankToNull(Json::str(s["externalUrl"]));
    Stream::Kind kind;
    if (!url.isNull()) kind = Stream::Kind::Direct;
    else if (!infoHash.isNull()) kind = Stream::Kind::Torrent;
    else if (!externalUrl.isNull()) kind = Stream::Kind::External;
    else return std::nullopt;

    const QJsonObject hints = s["behaviorHints"].toObject();
    const QString name = Json::str(s["name"]);
    const QString description = Json::str(s["description"]);
    const QString body = !description.isNull() ? description : Json::str(s["title"], QStringLiteral(""));
    const QString filename = Json::str(hints["filename"]);
    QStringList parts;
    for (const QString &p : {name, body, filename})
        if (!p.isNull()) parts.append(p);
    const QString all = parts.join('\n');

    StreamOption o;
    if (uhd.match(all).hasMatch()) { o.quality = "4K"; o.qualityRank = 4; }
    else if (fhd.match(all).hasMatch()) { o.quality = "1080p"; o.qualityRank = 3; }
    else if (hd.match(all).hasMatch()) { o.quality = "720p"; o.qualityRank = 2; }
    else if (sd.match(all).hasMatch()) { o.quality = "SD"; o.qualityRank = 1; }
    else { o.quality = ""; o.qualityRank = 0; }

    QStringList bodyLines;
    for (const QString &line : body.split('\n'))
        if (!line.trimmed().isEmpty()) bodyLines.append(line.trimmed());
    if (!filename.isNull()) o.title = filename;
    else {
        for (const QString &line : bodyLines)
            if (!emojiLine.match(line).hasMatch()) { o.title = line; break; }
        if (o.title.isNull() && !name.isNull()) o.title = name.split('\n').join(' ').trimmed();
        if (o.title.isNull()) o.title = Strings::get("streams_fallback_title", {index + 1});
    }

    const qint64 videoSize = hints["videoSize"].toInteger(0);
    const auto sizeMatch = sizeRx.match(body);
    if (videoSize > 0) {
        o.sizeLabel = formatBytes(videoSize);
        o.sizeBytes = videoSize;
    } else if (sizeMatch.hasMatch()) {
        const QString number = sizeMatch.captured(1).replace(',', '.');
        const QString unit = sizeMatch.captured(2).toUpper();
        o.sizeLabel = number + " " + unit;
        bool ok = false;
        const double n = number.toDouble(&ok);
        if (ok) o.sizeBytes = qint64(n * (unit == "TB" ? 1099511627776.0 : unit == "GB" ? 1073741824.0 : 1048576.0));
    }
    const auto source = sourceRx.match(body);
    if (source.hasMatch()) {
        const QString src = source.captured(1).trimmed();
        if (src.size() >= 2 && src.size() <= 40) o.source = src;
    }
    const auto seeds = seedsRx.match(body);
    if (seeds.hasMatch()) o.seeders = seeds.captured(1).toInt();
    auto flags = flagRx.globalMatch(body);
    while (flags.hasNext() && o.languages.size() < 6) {
        const QString f = flags.next().captured();
        if (!o.languages.contains(f)) o.languages.append(f);
    }
    for (const auto &[tag, rx] : tagRules)
        if (rx.match(all).hasMatch() && !o.tags.contains(tag)) o.tags.append(tag);
    o.cached = cachedTag.match(name).hasMatch();
    o.kind = kind;
    o.externalUrl = externalUrl;
    o.addonName = addonName;

    SavedStream saved;
    saved.url = url;
    if (!infoHash.isNull()) saved.infoHash = infoHash.toLower();
    if (s["fileIdx"].isDouble()) saved.fileIdx = s["fileIdx"].toInt();
    for (const QJsonValue &src : s["sources"].toArray()) {
        const QString t = src.toString();
        if (t.startsWith(QLatin1String("tracker:"))) saved.trackers.append(t.mid(8));
    }
    saved.filename = filename;
    const QJsonObject headers = hints["proxyHeaders"].toObject()["request"].toObject();
    for (auto it = headers.begin(); it != headers.end(); ++it) saved.headers.insert(it.key(), it.value().toString());
    saved.addonName = addonName;
    QStringList label;
    if (!o.quality.isEmpty()) label.append(o.quality);
    if (!o.sizeLabel.isEmpty()) label.append(o.sizeLabel);
    saved.label = label.join(" · ");
    saved.bingeGroup = Json::str(hints["bingeGroup"]);
    o.saved = saved;
    o.key = addonName + "#" + QString::number(index) + "#" + (!infoHash.isNull() ? infoHash : !url.isNull() ? url : externalUrl);
    return o;
}

void StreamParser::sort(QList<StreamOption> &options)
{
    std::stable_sort(options.begin(), options.end(), [](const StreamOption &a, const StreamOption &b) {
        if (a.cached != b.cached) return a.cached;
        const bool camA = a.tags.contains("CAM"), camB = b.tags.contains("CAM");
        if (camA != camB) return !camA;
        if (a.qualityRank != b.qualityRank) return a.qualityRank > b.qualityRank;
        return a.seeders > b.seeders;
    });
}

int StreamRules::maxRank(const Settings &settings)
{
    if (settings.autoMaxQuality == QLatin1String("4K")) return 4;
    if (settings.autoMaxQuality == QLatin1String("720p")) return 2;
    return 3;
}

bool StreamRules::allowed(const StreamOption &o, const Settings &settings, bool torrents)
{
    const qint64 maxBytes = settings.autoMaxSizeGb > 0 ? qint64(settings.autoMaxSizeGb) * 1073741824LL : -1;
    bool kindOk = false;
    switch (o.kind) {
    case Stream::Kind::Direct: kindOk = true; break;
    case Stream::Kind::Torrent: kindOk = torrents && (o.seeders < 0 || o.seeders > 0); break;
    case Stream::Kind::External: kindOk = false; break;
    }
    return kindOk && !o.tags.contains("CAM") && o.qualityRank <= maxRank(settings)
        && (maxBytes < 0 || o.sizeBytes < 0 || o.sizeBytes <= maxBytes);
}

std::optional<StreamOption> StreamRules::pick(const QList<StreamOption> &options, const Settings &settings, bool torrents, const std::optional<SavedStream> &previous)
{
    constexpr int enoughSeeds = 30;
    QList<StreamOption> ok;
    for (const StreamOption &o : options)
        if (allowed(o, settings, torrents)) ok.append(o);
    if (ok.isEmpty()) return std::nullopt;
    if (previous && !previous->bingeGroup.isEmpty())
        for (const StreamOption &o : ok)
            if (o.saved.bingeGroup == previous->bingeGroup) return o;
    auto seeds = [](const StreamOption &o) { return o.kind == Stream::Kind::Torrent ? std::min(std::max(o.seeders, 0), enoughSeeds) : enoughSeeds; };
    std::stable_sort(ok.begin(), ok.end(), [&](const StreamOption &a, const StreamOption &b) {
        if (a.cached != b.cached) return a.cached;
        if (a.qualityRank != b.qualityRank) return a.qualityRank > b.qualityRank;
        if (seeds(a) != seeds(b)) return seeds(a) > seeds(b);
        const qint64 sa = a.sizeBytes < 0 ? LLONG_MAX : a.sizeBytes, sb = b.sizeBytes < 0 ? LLONG_MAX : b.sizeBytes;
        return sa < sb;
    });
    return ok.first();
}
