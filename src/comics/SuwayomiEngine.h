#pragma once

#include <QCoro/QCoroTask>

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QtQml/qqmlregistration.h>

/**
 * Suwayomi on this computer, only if the user asks for it: Pierr downloads Suwayomi-Server and a Java
 * runtime (pinned, checked against their sha256), and runs it in the background while Pierr runs,
 * listening on 127.0.0.1 only. It shows up as the server "local"; its extensions are the ones the
 * user adds. Nothing of it is in the installer.
 */
class SuwayomiEngine : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    /** "absent", "downloading", "installed", "starting", "running" or "failed". */
    Q_PROPERTY(QString state READ state NOTIFY changed)
    /** Of the download, 0 to 1. */
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    /** What installing downloads, in MB. */
    Q_PROPERTY(int downloadMb READ downloadMb CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
public:
    static constexpr const char *ServerId = "local";

    explicit SuwayomiEngine(QObject *parent = nullptr);
    ~SuwayomiEngine() override;

    QString state() const { return m_state; }
    double progress() const { return m_progress; }
    QString message() const { return m_message; }
    int downloadMb() const;
    QString version() const;
    bool installed() const;

    Q_INVOKABLE void install();
    /** After a failure: starts it again, or installs it if it isn't. */
    Q_INVOKABLE void retry();
    /** Starts it (if installed and not running). */
    Q_INVOKABLE void start();
    Q_INVOKABLE void uninstall();
    /** Started and answering; false if it isn't installed or doesn't start. */
    QCoro::Task<bool> ready();
    /** Suwayomi's own "Local source" folder (series in folders, chapters as CBZ). */
    static QString localSourceDir();

Q_SIGNALS:
    void changed();

private:
    QCoro::Task<void> doInstall();
    QCoro::Task<bool> doStart();
    void setState(const QString &state, const QString &message = {});

    QString m_state;
    double m_progress = 0;
    QString m_message;
    QPointer<QProcess> m_process;
    int m_port = 0;
    bool m_starting = false;
    /** It was already running (not started by this Pierr). */
    bool m_adopted = false;
};
