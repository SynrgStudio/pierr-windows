#include "SettingsModel.h"

#include "AddonRepository.h"
#include "App.h"
#include "Async.h"
#include "Backup.h"
#include "Http.h"
#include "Paths.h"
#include "Strings.h"
#include "StremioAccount.h"

#include "Native.h"

#include <QDate>
#include <QDir>
#include <QGuiApplication>
#include <QWindow>
#include <QtConcurrent/QtConcurrentRun>
#include <QPointer>
#include <QUrl>

namespace {
QString localPath(const QString &file) { return file.startsWith(QLatin1String("file:")) ? QUrl(file).toLocalFile() : file; }

/** Opens a dialog over the app's window on its own thread; [then] gets the path if one was chosen. */
template<class Then>
void choose(QObject *context, Native::PathDialog kind, const QString &fileName, const QStringList &filter, Then then)
{
    QWindow *window = QGuiApplication::focusWindow();
    if (!window && !QGuiApplication::topLevelWindows().isEmpty()) window = QGuiApplication::topLevelWindows().first();
    const quintptr owner = window ? window->winId() : 0;
    QtConcurrent::run([=] { return Native::choosePath(kind, owner, fileName, filter); }).then(context, [then](const QString &path) {
        if (!path.isEmpty()) then(path);
    });
}
}

SettingsModel::SettingsModel(QObject *parent) : QObject(parent) {}

QString SettingsModel::defaultDownloads() const { return QDir::toNativeSeparators(Paths::defaultDownloads()); }

void SettingsModel::signIn(const QString &email, const QString &password)
{
    if (m_busy) return;
    m_busy = true;
    Q_EMIT busyChanged();
    QPointer<SettingsModel> self(this);
    Async::launch([self, email, password]() -> QCoro::Task<void> {
        App &app = App::instance();
        QString text;
        bool ok = false;
        try {
            co_await app.stremio().login(email, password);
            co_await app.sync()->pull();
            ok = true;
            text = Strings::get("settings_signed_in");
        } catch (const HttpError &e) {
            text = e.text.isEmpty() ? Strings::get("settings_sign_in_failed") : e.text;
        }
        Q_EMIT app.notice(text);
        if (!self) co_return;
        self->m_busy = false;
        Q_EMIT self->busyChanged();
        if (ok) Q_EMIT self->signedIn();
    });
}

void SettingsModel::sync()
{
    if (m_busy) return;
    m_busy = true;
    Q_EMIT busyChanged();
    QPointer<SettingsModel> self(this);
    Async::launch([self]() -> QCoro::Task<void> {
        App &app = App::instance();
        QString text;
        try {
            const int addons = co_await app.stremio().syncAddons();
            const StremioSync::Result lib = co_await app.sync()->pull();
            QStringList parts{Strings::plural("settings_sync_addons", addons, {addons})};
            if (lib.continueWatching > 0) parts.append(Strings::get("settings_sync_continue_watching", {lib.continueWatching}));
            if (lib.added > 0) parts.append(Strings::plural("settings_sync_added", lib.added, {lib.added}));
            text = parts.join(" · ");
        } catch (const HttpError &e) {
            text = e.text.isEmpty() ? Strings::get("settings_sync_failed") : e.text;
        }
        Q_EMIT app.notice(text);
        if (!self) co_return;
        self->m_busy = false;
        Q_EMIT self->busyChanged();
    });
}

void SettingsModel::signOut() { App::instance().stremio().logout(); }

void SettingsModel::addAddon(const QString &url)
{
    if (url.trimmed().isEmpty() || m_addingAddon) return;
    m_addingAddon = true;
    Q_EMIT busyChanged();
    QPointer<SettingsModel> self(this);
    Async::launch([self, url]() -> QCoro::Task<void> {
        App &app = App::instance();
        QString text;
        bool ok = false;
        try {
            const AddonEntry entry = co_await app.addons().fetchManifest(url);
            app.settings()->update([&](Settings &s) {
                s.addons.removeIf([&](const AddonEntry &a) { return a.id == entry.id; });
                s.addons.append(entry);
                s.addonsSeeded = true;
            });
            text = Strings::get("settings_addon_added", {entry.name});
            ok = true;
        } catch (const HttpError &e) {
            text = e.text.isEmpty() ? Strings::get("settings_addon_invalid") : e.text;
        }
        Q_EMIT app.notice(text);
        if (!self) co_return;
        self->m_addingAddon = false;
        Q_EMIT self->busyChanged();
        if (ok) Q_EMIT self->addonAdded();
    });
}

void SettingsModel::setAddonEnabled(const QString &transportUrl, bool enabled)
{
    App::instance().settings()->update([&](Settings &s) {
        for (AddonEntry &a : s.addons)
            if (a.transportUrl == transportUrl) a.enabled = enabled;
    });
}

void SettingsModel::removeAddon(const QString &transportUrl)
{
    App::instance().settings()->update([&](Settings &s) { s.addons.removeIf([&](const AddonEntry &a) { return a.transportUrl == transportUrl; }); });
}

void SettingsModel::saveTmdbKey(const QString &key)
{
    const QString trimmed = key.trimmed();
    App::instance().settings()->update([&](Settings &s) { s.tmdbKey = trimmed; });
    Q_EMIT message(Strings::get(trimmed.isEmpty() ? "settings_key_cleared" : "settings_key_saved"));
}

void SettingsModel::exportBackup(const QString &file)
{
    App &app = App::instance();
    const bool ok = Backup::exportTo(localPath(file), app.settings(), app.progress(), app.watchlist(), app.episodes(), app.watchLog());
    Q_EMIT message(Strings::get(ok ? "settings_backup_saved" : "settings_backup_write_failed"));
}

void SettingsModel::importBackup(const QString &file)
{
    App &app = App::instance();
    const auto result = Backup::importFrom(localPath(file), app.settings(), app.progress(), app.watchlist(), app.episodes(), app.watchLog());
    Q_EMIT message(result ? Strings::get("settings_backup_restored", {result->progress, result->list}) : Strings::get("settings_backup_failed"));
}

void SettingsModel::setDownloadFolder(const QString &folder)
{
    const QString path = folder.isEmpty() ? QString("") : QDir::toNativeSeparators(localPath(folder));
    App::instance().settings()->update([&](Settings &s) { s.downloadFolder = path; });
}

void SettingsModel::chooseDownloadFolder()
{
    choose(this, Native::PathDialog::Folder, {}, {}, [this](const QString &path) { setDownloadFolder(path); });
}

void SettingsModel::chooseExportFile()
{
    const QString name = "pierr-backup-" + QDate::currentDate().toString(Qt::ISODate) + ".json";
    choose(this, Native::PathDialog::SaveFile, name, {"JSON", "*.json"}, [this](const QString &path) { exportBackup(path); });
}

void SettingsModel::chooseImportFile()
{
    choose(this, Native::PathDialog::OpenFile, {}, {"JSON", "*.json"}, [this](const QString &path) { importBackup(path); });
}
