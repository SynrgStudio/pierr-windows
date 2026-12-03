#pragma once

#include "Progress.h"

#include <QJsonObject>
#include <QStringList>

#include <optional>

struct Settings;

namespace Stream {
Q_NAMESPACE
enum class Kind { Direct, Torrent, External };
Q_ENUM_NS(Kind)
}

/** A Stremio stream with the free-text bits (quality, size, seeds...) parsed into fields. */
struct StreamOption
{
    Q_GADGET
    Q_PROPERTY(QString key MEMBER key)
    Q_PROPERTY(QString addonName MEMBER addonName)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(QString quality MEMBER quality)
    Q_PROPERTY(int qualityRank MEMBER qualityRank)
    Q_PROPERTY(QStringList tags MEMBER tags)
    Q_PROPERTY(QString sizeLabel MEMBER sizeLabel)
    Q_PROPERTY(qint64 sizeBytes MEMBER sizeBytes)
    Q_PROPERTY(int seeders MEMBER seeders)
    Q_PROPERTY(QString source MEMBER source)
    Q_PROPERTY(QStringList languages MEMBER languages)
    Q_PROPERTY(bool cached MEMBER cached)
    Q_PROPERTY(Stream::Kind kind MEMBER kind)
    Q_PROPERTY(SavedStream saved MEMBER saved)
    Q_PROPERTY(QString externalUrl MEMBER externalUrl)
    Q_PROPERTY(bool playable READ playable STORED false)
public:
    bool operator==(const StreamOption &) const = default;
    QString key;
    QString addonName;
    QString title;
    /** "4K", "1080p", "720p", "SD" or "". */
    QString quality;
    /** 4, 3, 2, 1 or 0. */
    int qualityRank = 0;
    QStringList tags;
    QString sizeLabel;
    /** The file's size when the addon says it; -1 when unknown. */
    qint64 sizeBytes = -1;
    /** -1 when the addon doesn't say. */
    int seeders = -1;
    QString source;
    QStringList languages;
    bool cached = false;
    Stream::Kind kind = Stream::Kind::Direct;
    SavedStream saved;
    QString externalUrl;

    bool playable() const { return kind != Stream::Kind::External; }
};

namespace StreamParser {
std::optional<StreamOption> parse(const QString &addonName, int index, const QJsonObject &stream);
QString formatBytes(qint64 bytes);
/** Debrid-cached first, CAM last, then quality, then seeders (stable: addons keep their order). */
void sort(QList<StreamOption> &options);
}

/**
 * The automatic choice of a stream ("Watch now" with "Play the best stream" on, season and smart
 * downloads): within the user's limits (top quality, largest file), never a CAM or something that
 * can't play; then the same release as the previous episode, debrid-cached, highest quality,
 * enough seeds, smaller file. Ties keep the addons' order.
 */
namespace StreamRules {
int maxRank(const Settings &settings);
bool allowed(const StreamOption &option, const Settings &settings, bool torrents);
std::optional<StreamOption> pick(const QList<StreamOption> &options, const Settings &settings, bool torrents, const std::optional<SavedStream> &previous = std::nullopt);
}
