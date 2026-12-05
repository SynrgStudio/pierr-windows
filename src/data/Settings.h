#pragma once

#include "JsonStore.h"

#include <QObject>
#include <QStringList>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

struct AddonResource
{
    Q_GADGET
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QVariant types MEMBER types)
    Q_PROPERTY(QVariant idPrefixes MEMBER idPrefixes)
public:
    bool operator==(const AddonResource &) const = default;
    QString name;
    /** QStringList, or null for the manifest's own. */
    QVariant types;
    QVariant idPrefixes;
};

/** An installed Stremio addon. [transportUrl] is the manifest URL. */
struct AddonEntry
{
    Q_GADGET
    Q_PROPERTY(QString transportUrl MEMBER transportUrl)
    Q_PROPERTY(QString id MEMBER id)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString logo MEMBER logo)
    Q_PROPERTY(QList<AddonResource> resources MEMBER resources)
    Q_PROPERTY(QStringList types MEMBER types)
    Q_PROPERTY(QVariant idPrefixes MEMBER idPrefixes)
    Q_PROPERTY(bool enabled MEMBER enabled)
public:
    bool operator==(const AddonEntry &) const = default;
    QString transportUrl;
    QString id;
    QString name;
    QString logo;
    QList<AddonResource> resources;
    QStringList types;
    QVariant idPrefixes;
    bool enabled = true;

    QString baseUrl() const;
    bool supports(const QString &resource, const QString &type, const QString &id) const;
};

struct Settings
{
    Q_GADGET
    Q_PROPERTY(QString tmdbKey MEMBER tmdbKey)
    Q_PROPERTY(QString language MEMBER language)
    Q_PROPERTY(QString region MEMBER region)
    Q_PROPERTY(QString stremioAuthKey MEMBER stremioAuthKey)
    Q_PROPERTY(QString stremioEmail MEMBER stremioEmail)
    Q_PROPERTY(QList<AddonEntry> addons MEMBER addons)
    Q_PROPERTY(bool addonsSeeded MEMBER addonsSeeded)
    Q_PROPERTY(bool stremioPromptDismissed MEMBER stremioPromptDismissed)
    Q_PROPERTY(bool handoffAlerts MEMBER handoffAlerts)
    Q_PROPERTY(qint64 libraryChangeSeen MEMBER libraryChangeSeen)
    Q_PROPERTY(QString handoffNotified MEMBER handoffNotified)
    Q_PROPERTY(QString deviceId MEMBER deviceId)
    Q_PROPERTY(QString deviceName MEMBER deviceName)
    Q_PROPERTY(bool receiveDownloads MEMBER receiveDownloads)
    Q_PROPERTY(bool checkUpdates MEMBER checkUpdates)
    Q_PROPERTY(QString dismissedUpdate MEMBER dismissedUpdate)
    Q_PROPERTY(QString audioLanguage MEMBER audioLanguage)
    Q_PROPERTY(QString subtitleLanguage MEMBER subtitleLanguage)
    Q_PROPERTY(float subtitleScale MEMBER subtitleScale)
    Q_PROPERTY(QString subtitleColor MEMBER subtitleColor)
    Q_PROPERTY(QString subtitleEdge MEMBER subtitleEdge)
    Q_PROPERTY(QString subtitleFont MEMBER subtitleFont)
    Q_PROPERTY(QString subtitlePosition MEMBER subtitlePosition)
    Q_PROPERTY(bool nightMode MEMBER nightMode)
    Q_PROPERTY(bool dialogueBoost MEMBER dialogueBoost)
    Q_PROPERTY(int volumeBoost MEMBER volumeBoost)
    Q_PROPERTY(bool autoplayNext MEMBER autoplayNext)
    Q_PROPERTY(bool askOnMobileData MEMBER askOnMobileData)
    Q_PROPERTY(bool episodeAlerts MEMBER episodeAlerts)
    Q_PROPERTY(bool chapterAlerts MEMBER chapterAlerts)
    Q_PROPERTY(QString anilistToken MEMBER anilistToken)
    Q_PROPERTY(QString anilistUser MEMBER anilistUser)
    Q_PROPERTY(bool closeToTray MEMBER closeToTray)
    Q_PROPERTY(bool startWithWindows MEMBER startWithWindows)
    Q_PROPERTY(bool trayHintShown MEMBER trayHintShown)
    Q_PROPERTY(bool notificationPromptShown MEMBER notificationPromptShown)
    Q_PROPERTY(bool downloadWifiOnly MEMBER downloadWifiOnly)
    Q_PROPERTY(bool autoPlayBest MEMBER autoPlayBest)
    Q_PROPERTY(QString autoMaxQuality MEMBER autoMaxQuality)
    Q_PROPERTY(int autoMaxSizeGb MEMBER autoMaxSizeGb)
    Q_PROPERTY(bool smartDownloads MEMBER smartDownloads)
    Q_PROPERTY(QString downloadStorage MEMBER downloadStorage)
    Q_PROPERTY(QString downloadFolder MEMBER downloadFolder)
    Q_PROPERTY(QString appLanguage MEMBER appLanguage)
public:
    bool operator==(const Settings &) const = default;
    /** Optional personal TMDB key; without one, metadata comes from the keyless TMDB addon. */
    QString tmdbKey = QStringLiteral("");
    /** TMDB metadata language; the defaults follow the system on first run. */
    QString language = defaultMetadataLanguage();
    QString region = defaultRegion();
    QString stremioAuthKey;
    QString stremioEmail;
    QList<AddonEntry> addons;
    bool addonsSeeded = false;
    /** "Not now" on the Home card that offers to link the Stremio account. */
    bool stremioPromptDismissed = false;
    /** Notify when something was left part-way on another device signed in to the same account. */
    bool handoffAlerts = true;
    /** The newest library change the background check has seen (Stremio's datastoreMeta), epoch ms. */
    qint64 libraryChangeSeen = 0;
    /** The handoff already notified ("<key>@<updatedAt>"), so each one is announced once. */
    QString handoffNotified;
    /** This install among the account's devices ("Download on…", stremio/Devices.h); made on first use. */
    QString deviceId = QStringLiteral("");
    /** The name the account's other devices show for this one; "" is the computer's own name. */
    QString deviceName = QStringLiteral("");
    /** Downloads sent from the account's other devices start here. */
    bool receiveDownloads = true;
    /** Look for new versions when the app opens. */
    bool checkUpdates = true;
    /** The version whose offer got "Not now". */
    QString dismissedUpdate;
    /** ISO 639-1 code, or "" for the file's default track. */
    QString audioLanguage = QStringLiteral("");
    /** ISO 639-1 code, or "" for no subtitles. */
    QString subtitleLanguage = defaultSubtitleLanguage();
    float subtitleScale = 1.0f;
    QString subtitleColor = QStringLiteral("white");
    QString subtitleEdge = QStringLiteral("outline");
    QString subtitleFont = QStringLiteral("medium");
    QString subtitlePosition = QStringLiteral("normal");
    bool nightMode = false;
    bool dialogueBoost = false;
    /** Volume past 100 %: 100 (off), 150 or 200. */
    int volumeBoost = 100;
    bool autoplayNext = true;
    bool askOnMobileData = true;
    bool episodeAlerts = true;
    /** New chapters of the series followed in the reader are announced. */
    bool chapterAlerts = true;
    /** AniList's sign-in (its access token) and the account's name, for reading progress. */
    QString anilistToken = QStringLiteral("");
    QString anilistUser = QStringLiteral("");
    /** Closing the window leaves Pierr in the notification area (downloads and alerts go on). */
    bool closeToTray = true;
    /** Pierr starts with Windows, in the notification area. */
    bool startWithWindows = false;
    /** "Pierr is still running" was shown the first time the window closed to the tray. */
    bool trayHintShown = false;
    bool notificationPromptShown = false;
    bool downloadWifiOnly = true;
    /** "Watch now" plays the best stream by the rules (StreamRules) instead of opening the list. */
    bool autoPlayBest = false;
    /** "4K", "1080p" or "720p". */
    QString autoMaxQuality = QStringLiteral("1080p");
    /** In GB; 0 is any size. */
    int autoMaxSizeGb = 0;
    bool smartDownloads = false;
    QString downloadStorage = QStringLiteral("internal");
    /** "" is the default folder (Videos\Pierr). */
    QString downloadFolder = QStringLiteral("");
    /** "en", "es", "pt"; "" follows the system. */
    QString appLanguage = QStringLiteral("");

    static QString defaultMetadataLanguage();
    static QString defaultRegion();
    static QString defaultSubtitleLanguage();
};

/**
 * The settings (settings.json). C++ reads `current()` and changes them with `update()`; QML reads
 * `App.settings.values` and writes one with `App.settings.set("nightMode", true)`.
 */
class SettingsRepository : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QVariantMap values READ values NOTIFY changed)
public:
    explicit SettingsRepository(QObject *parent = nullptr);

    const Settings &current() const { return m_store.value(); }
    void update(const std::function<void(Settings &)> &change) { m_store.update(change); }

    QVariantMap values() const;
    Q_INVOKABLE void set(const QString &name, const QVariant &value);

Q_SIGNALS:
    void changed();

private:
    JsonStore<Settings> m_store;
};
