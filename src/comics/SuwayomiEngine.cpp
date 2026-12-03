#include "SuwayomiEngine.h"

#include "App.h"
#include "Async.h"
#include "Http.h"
#include "Native.h"
#include "Paths.h"
#include "Reading.h"
#include "Remote.h"
#include "WindowsJob.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTcpServer>
#include <QtConcurrentRun>

#include <QCoro/QCoroFuture>

#include <archive.h>
#include <archive_entry.h>

namespace {
// Pinned: what was checked to work together. Suwayomi's own Windows bundle uses this Java too.
const QString kServerVersion = QStringLiteral("v2.4.2373");
const QString kJarUrl = QStringLiteral("https://github.com/Suwayomi/Suwayomi-Server/releases/download/v2.4.2373/Suwayomi-Server-v2.4.2373.jar");
const QByteArray kJarSha = "dd05d523cc785b7acf90c9feac0bc84c53d5fb3af5ab2a33653646e2076e5217";
constexpr qint64 kJarSize = 182'957'524;
const QString kJreUrl = QStringLiteral("https://cdn.azul.com/zulu/bin/zulu25.38.201-ca-jre25.0.5.1-win_x64.zip");
const QByteArray kJreSha = "6c2c84c1541ea2db58bf15387454b21911505ede8d02cfcb7afba2de680ae379";
constexpr qint64 kJreSize = 58'634'200;

/** %LOCALAPPDATA%\Pierr\suwayomi; --bench and --tour (PIERR_DATA) keep theirs apart. */
QString root()
{
    const QString base = qEnvironmentVariableIsSet("LOCALAPPDATA") ? qEnvironmentVariable("LOCALAPPDATA") : QDir::homePath();
    const QString name = qEnvironmentVariableIsSet("PIERR_DATA") ? qEnvironmentVariable("PIERR_DATA") : QStringLiteral("Pierr");
    return QDir::cleanPath(base + "/" + name + "/suwayomi");
}
QString jarPath() { return root() + "/Suwayomi-Server.jar"; }
QString jreDir() { return root() + "/jre"; }
QString dataDir() { return root() + "/data"; }
QString versionFile() { return root() + "/version.txt"; }

QByteArray sha256Of(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(&file);
    return hash.result().toHex();
}

/** Unpacks a zip into [dest] (refusing paths that climb out of it); returns the error or "". */
QString unzip(const QString &zip, const QString &dest)
{
    struct archive *a = archive_read_new();
    archive_read_support_format_zip(a);
    QString error;
    if (archive_read_open_filename_w(a, reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(zip).utf16()), 1 << 16) != ARCHIVE_OK) {
        error = QString::fromUtf8(archive_error_string(a));
    } else {
        struct archive_entry *entry = nullptr;
        int status;
        while ((status = archive_read_next_header(a, &entry)) == ARCHIVE_OK) {
            const char *utf8 = archive_entry_pathname_utf8(entry);
            const QString target = QDir::toNativeSeparators(dest + "/" + QString::fromUtf8(utf8 ? utf8 : archive_entry_pathname(entry)));
            archive_entry_copy_pathname_w(entry, reinterpret_cast<const wchar_t *>(target.utf16()));
            if (archive_read_extract(a, entry, ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_SECURE_NODOTDOT | ARCHIVE_EXTRACT_SECURE_SYMLINKS) != ARCHIVE_OK) {
                error = QString::fromUtf8(archive_error_string(a));
                break;
            }
        }
        if (error.isEmpty() && status != ARCHIVE_EOF) error = QString::fromUtf8(archive_error_string(a));
    }
    archive_read_free(a);
    return error;
}

QString javaw()
{
    for (QDirIterator it(jreDir(), {"javaw.exe"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) return it.next();
    return {};
}

int freePort()
{
    QTcpServer server;
    server.listen(QHostAddress::LocalHost, 0);
    return server.serverPort();
}

/** The port it is known by: the "local" server's address (saved chapters point there), else the last one. */
int knownPort()
{
    if (const auto server = App::instance().reading()->server(QString::fromLatin1(SuwayomiEngine::ServerId))) {
        const int port = QUrl(server->url).port();
        if (port > 0) return port;
    }
    QFile in(root() + "/port.txt");
    return in.open(QIODevice::ReadOnly) ? in.readAll().trimmed().toInt() : 0;
}

bool portFree(int port)
{
    QTcpServer probe;
    return port > 0 && probe.listen(QHostAddress::LocalHost, quint16(port));
}

void savePort(int port)
{
    QSaveFile out(root() + "/port.txt");
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QByteArray::number(port));
        out.commit();
    }
}

/** Why it didn't start, from its own log: the last error written since [since]. */
QString startError(const QDateTime &since)
{
    QFile log(dataDir() + "/logs/application.log");
    if (!log.open(QIODevice::ReadOnly)) return {};
    const QStringList lines = QString::fromUtf8(log.readAll()).split('\n');
    static const QRegularExpression stamp(QStringLiteral("^(\\d{4}-\\d\\d-\\d\\d \\d\\d:\\d\\d:\\d\\d)"));
    for (qsizetype i = lines.size() - 1; i >= 0; --i) {
        const auto m = stamp.match(lines[i]);
        if (m.hasMatch() && QDateTime::fromString(m.captured(1), "yyyy-MM-dd HH:mm:ss") < since.addSecs(-1)) break;
        if (lines[i].contains(QLatin1String(" ERROR ")) || lines[i].contains(QLatin1String("Exception:"))) {
            // The message, without the time and the logger's name.
            QString line = lines[i].trimmed();
            const qsizetype dash = line.indexOf(QLatin1String(" - "));
            return dash > 0 ? line.mid(dash + 3) : line;
        }
    }
    return {};
}

/**
 * The settings Pierr needs, written into Suwayomi's server.conf before each start (the user's other
 * settings stay): only this computer can reach it, no web interface, tray icon or browser tab.
 */
void writeConfig(int port)
{
    QDir().mkpath(dataDir());
    const QString path = dataDir() + "/server.conf";
    QString text;
    QFile in(path);
    if (in.open(QIODevice::ReadOnly)) text = QString::fromUtf8(in.readAll());
    const QList<QPair<QString, QString>> settings{
        {"server.ip", "\"127.0.0.1\""},
        {"server.port", QString::number(port)},
        {"server.webUIEnabled", "false"},
        {"server.initialOpenInBrowserEnabled", "false"},
        {"server.systemTrayEnabled", "false"},
    };
    for (const auto &[key, value] : settings) {
        const QRegularExpression line(QStringLiteral("(?m)^\\s*%1\\s*[=:].*$").arg(QRegularExpression::escape(key)));
        const QString setting = key + " = " + value;
        if (text.contains(line)) text.replace(line, setting);
        else text += (text.isEmpty() || text.endsWith('\n') ? "" : "\n") + setting + "\n";
    }
    QSaveFile out(path);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(text.toUtf8());
        out.commit();
    }
}
}

SuwayomiEngine::SuwayomiEngine(QObject *parent) : QObject(parent) { m_state = installed() ? QStringLiteral("installed") : QStringLiteral("absent"); }

SuwayomiEngine::~SuwayomiEngine()
{
    if (m_process) m_process->kill();
}

QString SuwayomiEngine::localSourceDir() { return dataDir() + "/local"; }

int SuwayomiEngine::downloadMb() const { return int((kJarSize + kJreSize) / 1'000'000); }

QString SuwayomiEngine::version() const { return kServerVersion; }

bool SuwayomiEngine::installed() const
{
    QFile file(versionFile());
    return file.open(QIODevice::ReadOnly) && file.readAll().trimmed() == kServerVersion.toUtf8() && QFileInfo::exists(jarPath()) && !javaw().isEmpty();
}

void SuwayomiEngine::setState(const QString &state, const QString &message)
{
    m_state = state;
    m_message = message;
    Q_EMIT changed();
}

void SuwayomiEngine::install()
{
    if (m_state == QLatin1String("downloading") || installed()) return;
    Async::launch([self = QPointer<SuwayomiEngine>(this)]() -> QCoro::Task<void> {
        if (self) co_await self->doInstall();
    });
}

QCoro::Task<void> SuwayomiEngine::doInstall()
{
    QPointer<SuwayomiEngine> self(this);
    m_progress = 0;
    setState(QStringLiteral("downloading"));
    QDir().mkpath(root());
    const QString jreZip = root() + "/jre.zip";
    const QString jarPart = jarPath() + ".part";
    try {
        // The runtime first (the smaller part), then the server; the bar counts both.
        const double total = double(kJreSize + kJarSize);
        co_await Remote::download(QUrl(kJreUrl), {}, jreZip, [self, total](double f) {
            if (self) { self->m_progress = f * kJreSize / total; Q_EMIT self->changed(); }
        });
        co_await Remote::download(QUrl(kJarUrl), {}, jarPart, [self, total](double f) {
            if (self) { self->m_progress = (kJreSize + f * kJarSize) / total; Q_EMIT self->changed(); }
        });
    } catch (const HttpError &e) {
        QFile::remove(jreZip);
        QFile::remove(jarPart);
        if (self) setState(QStringLiteral("failed"), e.text);
        co_return;
    }
    if (!self) co_return;
    // Checked and unpacked on a worker thread: 240 MB of hashing.
    const QString error = co_await QtConcurrent::run([jreZip, jarPart]() -> QString {
        if (sha256Of(jreZip) != kJreSha || sha256Of(jarPart) != kJarSha) return QStringLiteral("checksum mismatch");
        QDir(jreDir()).removeRecursively();
        const QString unzipError = unzip(jreZip, jreDir());
        if (!unzipError.isEmpty()) return unzipError;
        QFile::remove(jarPath());
        if (!QFile::rename(jarPart, jarPath())) return QStringLiteral("could not move the server into place");
        QSaveFile version(versionFile());
        if (!version.open(QIODevice::WriteOnly)) return version.errorString();
        version.write(kServerVersion.toUtf8());
        return version.commit() ? QString() : version.errorString();
    });
    QFile::remove(jreZip);
    QFile::remove(jarPart);
    if (!self) co_return;
    if (!error.isEmpty() || javaw().isEmpty()) {
        setState(QStringLiteral("failed"), error.isEmpty() ? QStringLiteral("no javaw.exe in the runtime") : error);
        co_return;
    }
    setState(QStringLiteral("installed"));
    start();
}

void SuwayomiEngine::retry()
{
    if (installed()) start();
    else install();
}

void SuwayomiEngine::start()
{
    Async::launch([self = QPointer<SuwayomiEngine>(this)]() -> QCoro::Task<void> {
        if (self) co_await self->ready();
    });
}

QCoro::Task<bool> SuwayomiEngine::ready()
{
    if (m_state == QLatin1String("running") && (m_adopted || (m_process && m_process->state() == QProcess::Running))) co_return true;
    // Someone else is starting it: wait for that.
    if (m_starting) {
        QPointer<SuwayomiEngine> self(this);
        for (int i = 0; i < 1200 && self && self->m_starting; ++i) co_await Async::sleep(100);
        co_return self && self->m_state == QLatin1String("running");
    }
    if (!installed()) co_return false;
    co_return co_await doStart();
}

QCoro::Task<bool> SuwayomiEngine::doStart()
{
    QPointer<SuwayomiEngine> self(this);
    m_starting = true;
    setState(QStringLiteral("starting"));
    m_port = knownPort();
    // One already answering there (left from before, or started by another Pierr window): that one
    // is used, and made to end with this Pierr. A second one couldn't open the database.
    if (m_port > 0 && !portFree(m_port)) {
        const int status = co_await Http::instance().head(QUrl(QStringLiteral("http://127.0.0.1:%1/api/graphql").arg(m_port)), 2'000);
        if (!self) co_return false;
        if (status > 0) {
            if (const qint64 pid = Native::processListeningOn(quint16(m_port))) WindowsJob::add(pid);
            m_adopted = true;
            m_starting = false;
            App::instance().reading()->setLocalServer(QStringLiteral("http://127.0.0.1:%1").arg(m_port));
            setState(QStringLiteral("running"));
            co_return true;
        }
        m_port = 0;
    }
    if (!portFree(m_port)) m_port = freePort();
    savePort(m_port);
    writeConfig(m_port);
    const QDateTime startedAt = QDateTime::currentDateTime();
    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    auto log = std::make_shared<QStringList>();
    connect(process, &QProcess::readyRead, process, [process, log] {
        for (const QByteArray &line : process->readAll().split('\n'))
            if (!line.trimmed().isEmpty()) log->append(QString::fromUtf8(line.trimmed()));
        while (log->size() > 30) log->removeFirst();
    });
    process->setWorkingDirectory(dataDir());
    // Its own temp folder: its picture cache lives there, and two Suwayomis sharing one trip over it.
    QDir().mkpath(root() + "/tmp");
    process->start(javaw(), {"-Dsuwayomi.tachidesk.config.server.rootDir=" + QDir::toNativeSeparators(dataDir()), "-Djava.awt.headless=true",
                             "-Djava.io.tmpdir=" + QDir::toNativeSeparators(root() + "/tmp"), "-Xmx1g", "-jar", QDir::toNativeSeparators(jarPath())});
    if (!process->waitForStarted(10'000)) {
        const QString error = process->errorString();
        process->deleteLater();
        m_starting = false;
        setState(QStringLiteral("failed"), error);
        co_return false;
    }
    // It ends with Pierr, however Pierr ends.
    WindowsJob::add(process->processId());
    m_process = process;
    const QUrl probe(QStringLiteral("http://127.0.0.1:%1/api/graphql").arg(m_port));
    // The first start sets up its database: it can take a while.
    const qint64 until = QDateTime::currentMSecsSinceEpoch() + 120'000;
    bool up = false;
    while (QDateTime::currentMSecsSinceEpoch() < until) {
        if (!self || !process || process->state() != QProcess::Running) break;
        const int status = co_await Http::instance().head(probe, 2'000);
        if (status > 0) {
            up = true;
            break;
        }
        co_await Async::sleep(500);
    }
    if (!self) co_return false;
    m_starting = false;
    if (!up) {
        if (process) process->kill();
        // What its log says went wrong, not its last line (usually an INFO).
        const QString error = startError(startedAt);
        setState(QStringLiteral("failed"), !error.isEmpty() ? error : QStringLiteral("it closed while starting"));
        co_return false;
    }
    App::instance().reading()->setLocalServer(QStringLiteral("http://127.0.0.1:%1").arg(m_port));
    setState(QStringLiteral("running"));
    co_return true;
}

void SuwayomiEngine::uninstall()
{
    if (m_process) {
        m_process->kill();
        m_process->waitForFinished(5'000);
    }
    App::instance().reading()->removeServer(QString::fromLatin1(ServerId));
    QDir(root()).removeRecursively();
    setState(QStringLiteral("absent"));
}
