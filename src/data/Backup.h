#pragma once

#include "Progress.h"
#include "Settings.h"
#include "WatchLog.h"
#include "Watchlist.h"

#include <QString>

class EpisodeCalendar;

/** The backup file: everything that lives only on this computer, in one JSON file the user keeps. */
struct BackupFile
{
    Q_GADGET
    Q_PROPERTY(QString format MEMBER format)
    Q_PROPERTY(int version MEMBER version)
    Q_PROPERTY(QString appVersion MEMBER appVersion)
    Q_PROPERTY(qint64 exportedAt MEMBER exportedAt)
    Q_PROPERTY(QVariant settings READ settingsVariant WRITE setSettingsVariant)
    Q_PROPERTY(ProgressData progress MEMBER progress)
    Q_PROPERTY(WatchlistData watchlist MEMBER watchlist)
    Q_PROPERTY(QList<int> muted MEMBER muted)
    Q_PROPERTY(WatchLog watchLog MEMBER watchLog)
public:
    bool operator==(const BackupFile &) const = default;
    QString format = QStringLiteral("pierr-backup");
    int version = 1;
    QString appVersion = QStringLiteral("");
    qint64 exportedAt = 0;
    std::optional<Settings> settings;
    ProgressData progress;
    WatchlistData watchlist;
    /** Series whose new-episode notices are off. */
    QList<int> muted;
    WatchLog watchLog;

    QVariant settingsVariant() const { return Json::variant(settings); }
    void setSettingsVariant(const QVariant &v) { settings = Json::optional<Settings>(v); }
};

/**
 * Export and import of what Pierr keeps here: progress (with per-title track and intro choices),
 * My list, muted series, settings with the addons, and the stats' time log. The same format as
 * the Android app's, so a backup moves between them. The Stremio sign-in and the TMDB key are never
 * written. Importing merges: newer progress wins, lists are joined, settings come back without
 * touching the sign-in or the key.
 */
namespace Backup {
struct Result
{
    int progress = 0;
    int list = 0;
};
/** Writes the backup to [path]; false if it couldn't. */
bool exportTo(const QString &path, SettingsRepository *settings, ProgressRepository *progress, WatchlistRepository *watchlist, EpisodeCalendar *episodes, WatchLogRepository *watchLog);
/** Reads [path]; nullopt if it isn't a backup. */
std::optional<Result> importFrom(const QString &path, SettingsRepository *settings, ProgressRepository *progress, WatchlistRepository *watchlist, EpisodeCalendar *episodes, WatchLogRepository *watchLog);
}
