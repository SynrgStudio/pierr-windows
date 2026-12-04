#include "Updater.h"

#include "App.h"
#include "Async.h"
#include "Http.h"
#include "Json.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>

#include <QCoro/QCoroNetworkReply>

namespace {
const QString kReleases = QStringLiteral("https://api.github.com/repos/SynrgStudio/pierr-android/releases?per_page=20");
const QRegularExpression kInstaller(QStringLiteral(R"(^Pierr-(\d+(?:\.\d+)*)\.msi$)"));
}

Updater &Updater::instance()
{
    static Updater *updater = new Updater(&App::instance());
    return *updater;
}

Updater *Updater::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(&instance(), QJSEngine::CppOwnership);
    return &instance();
}

Updater::Updater(QObject *parent) : QObject(parent)
{
    connect(App::instance().settings(), &SettingsRepository::changed, this, &Updater::changed);
}

int Updater::compareVersions(const QString &a, const QString &b)
{
    const QStringList x = a.split('.'), y = b.split('.');
    for (int i = 0; i < std::max(x.size(), y.size()); ++i) {
        const int p = i < x.size() ? x[i].toInt() : 0, q = i < y.size() ? y[i].toInt() : 0;
        if (p != q) return p < q ? -1 : 1;
    }
    return 0;
}

bool Updater::visibleOnHome() const
{
    if (m_state == QLatin1String("idle")) return false;
    if (m_state == QLatin1String("available")) return m_release.value("version").toString() != App::instance().settings()->current().dismissedUpdate;
    return true;
}

void Updater::setState(const QString &state, const QString &message)
{
    m_state = state;
    m_message = message;
    Q_EMIT changed();
}

void Updater::checkInBackground()
{
    if (!App::instance().settings()->current().checkUpdates) return;
    Async::launch([this]() -> QCoro::Task<void> { co_await check(); });
}

void Updater::checkNow()
{
    Async::launch([this]() -> QCoro::Task<void> {
        try {
            Q_EMIT checked(co_await check());
        } catch (...) {
            Q_EMIT checkFailed();
        }
    });
}

QCoro::Task<bool> Updater::check()
{
    const QJsonDocument doc = co_await Http::instance().getJson(QUrl(kReleases), {{"Accept", "application/vnd.github+json"}});
    QVariantMap newest;
    for (const QJsonValue &v : doc.array()) {
        const QJsonObject r = v.toObject();
        if (r["draft"].toBool() || r["prerelease"].toBool()) continue;
        for (const QJsonValue &a : r["assets"].toArray()) {
            const QJsonObject asset = a.toObject();
            const auto m = kInstaller.match(asset["name"].toString());
            if (!m.hasMatch()) continue;
            const QString version = m.captured(1);
            if (!newest.isEmpty() && compareVersions(version, newest.value("version").toString()) <= 0) break;
            newest = {
                {"version", version},
                {"notes", Json::str(r["body"], "")},
                {"url", asset["browser_download_url"].toString()},
                {"size", double(asset["size"].toInteger())},
                {"sha256", Json::str(asset["digest"], "").remove(QStringLiteral("sha256:"))},
            };
            break;
        }
    }
    const bool found = !newest.isEmpty() && compareVersions(newest.value("version").toString(), QStringLiteral(PIERR_VERSION)) > 0;
    if (found) m_release = newest;
    if (m_state == QLatin1String("idle") || m_state == QLatin1String("available")) setState(found ? "available" : "idle");
    co_return found;
}

void Updater::install()
{
    if (m_release.isEmpty()) return;
    const QString path = QDir::temp().filePath("Pierr-" + m_release.value("version").toString() + ".msi");
    Async::launch([this, path]() -> QCoro::Task<void> {
        try {
            co_await download(path);
        } catch (const HttpError &e) {
            setState("failed", e.text);
            co_return;
        }
        setState("installing");
        // Everything on disk before the installer starts: it ends any Pierr still running.
        App::instance().writeAll();
        // LAUNCHAPP: the installer opens the new version when it is done.
        if (!QProcess::startDetached("msiexec", {"/i", QDir::toNativeSeparators(path), "/passive", "/norestart", "LAUNCHAPP=1"})) {
            setState("failed", "msiexec failed");
            co_return;
        }
        Q_EMIT quitRequested();
    });
}

QCoro::Task<void> Updater::download(QString path)
{
    m_fraction = 0;
    setState("downloading");
    QNetworkRequest request{QUrl(m_release.value("url").toString())};
    request.setRawHeader("User-Agent", Http::userAgent());
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    std::unique_ptr<QNetworkReply, void (*)(QNetworkReply *)> reply(Http::instance().network()->get(request), [](QNetworkReply *r) { r->deleteLater(); });
    QFile out(path);
    if (!out.open(QIODevice::WriteOnly)) throw HttpError(0, out.errorString());
    QCryptographicHash hash(QCryptographicHash::Sha256);
    const double size = m_release.value("size").toDouble();
    QNetworkReply *r = reply.get();
    connect(r, &QNetworkReply::readyRead, this, [&, r] {
        const QByteArray chunk = r->readAll();
        out.write(chunk);
        hash.addData(chunk);
        const qint64 total = r->header(QNetworkRequest::ContentLengthHeader).toLongLong();
        if (total > 0 || size > 0) {
            m_fraction = double(out.size()) / (total > 0 ? total : size);
            Q_EMIT changed();
        }
    });
    co_await r;
    out.close();
    if (r->error() != QNetworkReply::NoError) throw HttpError(0, r->errorString());
    const QString expected = m_release.value("sha256").toString();
    if (!expected.isEmpty() && QString::fromLatin1(hash.result().toHex()).compare(expected, Qt::CaseInsensitive) != 0) {
        QFile::remove(path);
        throw HttpError(0, "checksum mismatch");
    }
}

void Updater::dismiss()
{
    const QString version = m_release.value("version").toString();
    App::instance().settings()->update([&](Settings &s) { s.dismissedUpdate = version; });
}
