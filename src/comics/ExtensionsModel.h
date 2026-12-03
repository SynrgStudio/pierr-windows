#pragma once

#include <QJsonArray>
#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

/**
 * The extensions of a Suwayomi server, for their screen: the stores the user added by hand (Pierr
 * names none), what they offer, and installing, updating and removing. It opens on what the server
 * already knows (fast); the stores are asked again on "refresh" and after adding one.
 */
class ExtensionsModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    /** {name, indexUrl, badge}. */
    Q_PROPERTY(QVariantList stores READ stores NOTIFY changed)
    /** What the filters let through, installed first, then by name:
     *  {pkgName, name, lang, version, icon, installed, hasUpdate, obsolete, nsfw}. */
    Q_PROPERTY(QVariantList extensions READ extensions NOTIFY changed)
    /** The languages on offer, most extensions first: {code, count}. */
    Q_PROPERTY(QVariantList languages READ languages NOTIFY changed)
    /** "" (all), "installed", or a language code. */
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY changed)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY changed)
    /** Adult extensions are hidden unless asked for (as in Mihon). */
    Q_PROPERTY(bool showNsfw READ showNsfw WRITE setShowNsfw NOTIFY changed)
    Q_PROPERTY(int installedCount READ installedCount NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    /** The extension being installed, updated or removed. */
    Q_PROPERTY(QString busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit ExtensionsModel(QObject *parent = nullptr);

    QVariantList stores() const { return m_stores; }
    QVariantList extensions() const;
    QVariantList languages() const;
    QString language() const { return m_language; }
    void setLanguage(const QString &language);
    QString filter() const { return m_filter; }
    bool showNsfw() const { return m_showNsfw; }
    void setShowNsfw(bool show) { if (show != m_showNsfw) { m_showNsfw = show; Q_EMIT changed(); } }
    void setFilter(const QString &filter);
    int installedCount() const;
    bool loading() const { return m_loading; }
    QString busy() const { return m_busy; }
    QString error() const { return m_error; }

    Q_INVOKABLE void load(const QString &serverId);
    /** Asks the stores again for what they offer. */
    Q_INVOKABLE void refresh();
    /** One or several stores, as pasted (GitHub pages and app links too). */
    Q_INVOKABLE void addStore(const QString &text);
    Q_INVOKABLE void removeStore(const QString &indexUrl);
    Q_INVOKABLE void install(const QString &pkgName);
    Q_INVOKABLE void update(const QString &pkgName);
    Q_INVOKABLE void uninstall(const QString &pkgName);

Q_SIGNALS:
    void changed();

private:
    void reloadLocal();
    void run(const QString &query, const QJsonObject &variables, const QString &busy, bool thenLocal);
    void take(const QJsonObject &data);

    QString m_serverId;
    QVariantList m_stores;
    QJsonArray m_extensions;
    QString m_language;
    bool m_languageChosen = false;
    QString m_filter;
    bool m_showNsfw = false;
    bool m_loading = false;
    QString m_busy;
    QString m_error;
};
