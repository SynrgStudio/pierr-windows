#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

/** What Settings does besides plain values: the Stremio account, addons, the TMDB key, backups. */
class SettingsModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool addingAddon READ addingAddon NOTIFY busyChanged)
    Q_PROPERTY(QString defaultDownloads READ defaultDownloads CONSTANT)
public:
    explicit SettingsModel(QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    bool addingAddon() const { return m_addingAddon; }
    QString defaultDownloads() const;

    Q_INVOKABLE void signIn(const QString &email, const QString &password);
    /** The account's addons, then its library. */
    Q_INVOKABLE void sync();
    Q_INVOKABLE void signOut();
    Q_INVOKABLE void addAddon(const QString &url);
    Q_INVOKABLE void setAddonEnabled(const QString &transportUrl, bool enabled);
    Q_INVOKABLE void removeAddon(const QString &transportUrl);
    Q_INVOKABLE void saveTmdbKey(const QString &key);
    /** A local path or file:// URL from a file dialog. */
    Q_INVOKABLE void exportBackup(const QString &file);
    Q_INVOKABLE void importBackup(const QString &file);
    Q_INVOKABLE void setDownloadFolder(const QString &folder);
    /** Windows' own dialogs, then the matching action above. */
    Q_INVOKABLE void chooseDownloadFolder();
    Q_INVOKABLE void chooseExportFile();
    Q_INVOKABLE void chooseImportFile();

Q_SIGNALS:
    void busyChanged();
    /** A short note for a toast. */
    void message(const QString &text);
    /** Signed in: the form clears its password. */
    void signedIn();
    void addonAdded();

private:
    bool m_busy = false;
    bool m_addingAddon = false;
};
