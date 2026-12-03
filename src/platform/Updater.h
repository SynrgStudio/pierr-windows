#pragma once

#include <QObject>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <QCoro/QCoroTask>

class QQmlEngine;
class QJSEngine;

/**
 * Updates from GitHub Releases: the newest release with a `Pierr-<version>.msi`, newer than this
 * one. The installer is per user (no admin prompt) and upgrades this install in place.
 */
class Updater : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    /** "idle", "available", "downloading", "installing" or "failed". */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    /** {version, notes, url, size, sha256} of the newer release, when there is one. */
    Q_PROPERTY(QVariantMap release READ release NOTIFY changed)
    Q_PROPERTY(double fraction READ fraction NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    /** Home shows the offer (unless this version got "Not now"). */
    Q_PROPERTY(bool visibleOnHome READ visibleOnHome NOTIFY changed)
public:
    static Updater &instance();
    static Updater *create(QQmlEngine *, QJSEngine *);

    QString state() const { return m_state; }
    QVariantMap release() const { return m_release; }
    double fraction() const { return m_fraction; }
    QString message() const { return m_message; }
    bool visibleOnHome() const;

    /** On start, when Settings allow it; errors stay quiet. */
    void checkInBackground();
    /** Checks now; the result comes back as checked(found) or failed. */
    Q_INVOKABLE void checkNow();
    Q_INVOKABLE void install();
    Q_INVOKABLE void dismiss();

    static int compareVersions(const QString &a, const QString &b);

Q_SIGNALS:
    void changed();
    void checked(bool found);
    void checkFailed();
    /** The installer runs: the app closes so it can replace the files. */
    void quitRequested();

private:
    explicit Updater(QObject *parent = nullptr);
    QCoro::Task<bool> check();
    QCoro::Task<void> download(QString path);
    void setState(const QString &state, const QString &message = {});

    QString m_state = QStringLiteral("idle");
    QVariantMap m_release;
    double m_fraction = 0;
    QString m_message;
};
