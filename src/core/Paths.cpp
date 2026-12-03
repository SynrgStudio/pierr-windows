#include "Paths.h"

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>

QString Paths::ensure(const QString &dir)
{
    QDir().mkpath(dir);
    return dir;
}

QString Paths::data()
{
    static const QString dir = [] {
        const QString name = qEnvironmentVariableIsSet("PIERR_DATA") ? qEnvironmentVariable("PIERR_DATA") : QStringLiteral("Pierr");
        const QString base = qEnvironmentVariableIsSet("APPDATA") ? qEnvironmentVariable("APPDATA") : QDir::homePath();
        return ensure(QDir::cleanPath(base + "/" + name));
    }();
    return dir;
}

QString Paths::cache()
{
    static const QString dir = [] {
        // A PIERR_DATA run (--bench, --tour, tests) gets its own cache too: its torrents and images
        // must not land in the real one.
        const QString name = qEnvironmentVariableIsSet("PIERR_DATA") ? qEnvironmentVariable("PIERR_DATA") : QStringLiteral("Pierr");
        const QString base = qEnvironmentVariableIsSet("LOCALAPPDATA") ? qEnvironmentVariable("LOCALAPPDATA") : QDir::homePath();
        return ensure(QDir::cleanPath(base + "/" + name + "/cache"));
    }();
    return dir;
}

QString Paths::defaultDownloads()
{
    const QString videos = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    return QDir::cleanPath((videos.isEmpty() ? QDir::homePath() + "/Videos" : videos) + "/Pierr");
}

QString Paths::appDir() { return QCoreApplication::applicationDirPath(); }
