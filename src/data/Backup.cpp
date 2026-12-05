#include "Backup.h"

#include "EpisodeCalendar.h"

#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>

bool Backup::exportTo(const QString &path, SettingsRepository *settings, ProgressRepository *progress, WatchlistRepository *watchlist, EpisodeCalendar *episodes, WatchLogRepository *watchLog)
{
    Settings saved = settings->current();
    saved.stremioAuthKey = QString();
    saved.stremioEmail = QString();
    saved.tmdbKey = QStringLiteral("");
    BackupFile file;
    file.appVersion = QStringLiteral(PIERR_VERSION);
    file.exportedAt = QDateTime::currentMSecsSinceEpoch();
    file.settings = saved;
    file.progress = progress->data();
    file.watchlist.entries = watchlist->entries();
    file.muted = episodes->data().muted;
    file.watchLog = watchLog->value();
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.write(QJsonDocument(Json::toObject(file)).toJson(QJsonDocument::Compact));
    return out.commit();
}

std::optional<Backup::Result> Backup::importFrom(const QString &path, SettingsRepository *settings, ProgressRepository *progress, WatchlistRepository *watchlist, EpisodeCalendar *episodes, WatchLogRepository *watchLog)
{
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) return std::nullopt;
    const QJsonDocument doc = QJsonDocument::fromJson(in.readAll());
    if (!doc.isObject()) return std::nullopt;
    const BackupFile file = Json::fromObject<BackupFile>(doc.object());
    // Backups made while the Android app was called Harbor say so.
    if (file.format != QLatin1String("pierr-backup") && file.format != QLatin1String("harbor-backup")) return std::nullopt;
    if (file.settings) {
        const Settings saved = *file.settings;
        settings->update([&](Settings &current) {
            Settings merged = saved;
            merged.stremioAuthKey = current.stremioAuthKey;
            merged.stremioEmail = current.stremioEmail;
            merged.tmdbKey = current.tmdbKey;
            // Addons on both sides stay; this computer's own copy wins for the same addon.
            merged.addons = current.addons;
            for (const AddonEntry &a : saved.addons)
                if (std::none_of(current.addons.begin(), current.addons.end(), [&](const AddonEntry &c) { return c.id == a.id; })) merged.addons.append(a);
            merged.addonsSeeded = true;
            merged.notificationPromptShown = current.notificationPromptShown;
            merged.dismissedUpdate = current.dismissedUpdate;
            // The interface language and the download folder belong to this computer.
            merged.appLanguage = current.appLanguage;
            merged.downloadFolder = current.downloadFolder;
            // So does its place among the account's devices (a phone's backup must not take it).
            merged.deviceId = current.deviceId;
            merged.deviceName = current.deviceName;
            current = merged;
        });
    }
    Result result;
    result.progress = progress->merge(file.progress);
    for (const WatchlistEntry &e : file.watchlist.entries)
        if (!watchlist->contains(e.item.type, e.item.id)) {
            watchlist->add(e);
            ++result.list;
        }
    for (int id : file.muted) episodes->setMuted(id, {}, true);
    watchLog->merge(file.watchLog);
    return result;
}
