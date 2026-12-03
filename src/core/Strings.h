#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

/**
 * The interface text: the Android app's strings.xml (and the desktop's own), in English, Spanish
 * and Portuguese (scripts/sync-strings.ps1 copies them into strings/). Android's format
 * placeholders (%1$s, %d, %.1f) and plurals (one/other) work as there.
 *
 * QML: `S.t("nav_home")`, `S.t("common_season_n", [2])`, `S.p("settings_sync_addons", n, [n])`.
 */
class Strings : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(S)
    QML_SINGLETON
    /** "en", "es" or "pt": what the text is in now. */
    Q_PROPERTY(QString language READ language NOTIFY languageChanged)
public:
    static Strings &instance();
    static Strings *create(QQmlEngine *, QJSEngine *);

    /** "" follows the system. */
    void setLanguage(const QString &language);
    QString language() const { return m_language; }

    Q_INVOKABLE QString t(const QString &key, const QVariantList &args = {}) const;
    Q_INVOKABLE QString p(const QString &key, int count, const QVariantList &args = {}) const;

    static QString get(const QString &key, const QVariantList &args = {}) { return instance().t(key, args); }
    static QString plural(const QString &key, int count, const QVariantList &args = {}) { return instance().p(key, count, args); }
    static QString format(const QString &pattern, const QVariantList &args);

Q_SIGNALS:
    void languageChanged();

private:
    explicit Strings(QObject *parent = nullptr);
    void load(const QString &folder);

    QString m_language;
    QHash<QString, QString> m_text;
    /** key -> quantity ("one", "other", ...) -> text */
    QHash<QString, QHash<QString, QString>> m_plurals;
};
