#pragma once

#include "Settings.h"
#include "StreamOption.h"

#include <QHash>
#include <QJsonObject>

#include <QCoro/QCoroTask>

#include <functional>
#include <memory>

/** One addon's answer for a title's streams, as it comes in. */
struct AddonStreams
{
    enum class State { Loading, Loaded, Failed };
    AddonEntry addon;
    State state = State::Loading;
    QList<StreamOption> streams;
    QString message;
};

/** One video of a series as a metadata addon lists it. */
struct SeriesVideo
{
    QString id;
    std::optional<int> season, episode;
    std::optional<qint64> released;
};

struct StremioSubtitle
{
    QString id, url, lang;
};

class AddonRepository
{
public:
    static constexpr const char *OpenSubtitles = "https://opensubtitles-v3.strem.io/manifest.json";

    explicit AddonRepository(SettingsRepository *settings) : m_settings(settings) {}

    /** A series' videos in the order Stremio keeps its "watched" marks: season, episode, release
     *  date; from the first addon in the account's order with metadata for it (usually Cinemeta). */
    QCoro::Task<QList<SeriesVideo>> seriesVideos(QString imdb);
    /** Accepts https://…/manifest.json, stremio://…/manifest.json or a bare addon base URL. */
    static QString normalizeUrl(const QString &raw);
    QCoro::Task<AddonEntry> fetchManifest(QString rawUrl);
    static AddonEntry parseManifest(const QString &transportUrl, const QJsonObject &manifest);
    /** First launch: only OpenSubtitles v3, the official addon every new Stremio account has too. */
    QCoro::Task<void> seedDefaultsIfNeeded();
    /** Asks every enabled addon at once; [update] gets each one's state as soon as it changes,
     *  [done] once all answered (both stop when [cancelled] is set). */
    void streams(QString type, QString id, std::function<void(const AddonStreams &)> update, std::function<void()> done, std::shared_ptr<bool> cancelled);
    QCoro::Task<QList<StremioSubtitle>> subtitles(QString type, QString id, QString extra = {});

private:
    static QCoro::Task<QByteArray> getText(QString url, int timeoutMs = 25'000);

    SettingsRepository *m_settings;
    QHash<QString, QPair<qint64, QList<SeriesVideo>>> m_series;
};
