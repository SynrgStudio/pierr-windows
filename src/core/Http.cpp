#include "Http.h"

#include "Paths.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QSaveFile>

#include <QCoro/QCoroNetworkReply>

#include <memory>

Http &Http::instance()
{
    static Http *http = new Http();
    return *http;
}

Http::Http()
{
    auto cache = new QNetworkDiskCache(this);
    cache->setCacheDirectory(Paths::ensure(Paths::cache() + "/http"));
    cache->setMaximumCacheSize(64LL * 1024 * 1024);
    m_network.setCache(cache);
    m_network.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    m_keptDir = Paths::ensure(Paths::cache() + "/api");
}

QByteArray Http::userAgent() { return QByteArray("Pierr/") + PIERR_VERSION; }

int Http::keepSeconds(const QUrl &url)
{
    const QString host = url.host();
    const QString path = url.path();
    if (host == QLatin1String("api.themoviedb.org")) return 60 * 60;
    if (host == QLatin1String("tmdb.elfhosted.com") && path.contains(QLatin1String("/catalog/"))) return 3 * 60 * 60;
    if (path.endsWith(QLatin1String("/manifest.json"))) return 6 * 60 * 60;
    // Sagas and filmographies: they change on the scale of months.
    if (host == QLatin1String("query.wikidata.org")) return 7 * 24 * 60 * 60;
    return 0;
}

QString Http::keptFile(const QUrl &url) const
{
    return m_keptDir + "/" + QString::fromLatin1(QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha1).toHex());
}

QCoro::Task<QByteArray> Http::send(QByteArray verb, QUrl url, QByteArray body, QByteArray contentType, Headers headers, int timeoutMs)
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", userAgent());
    for (const auto &[name, value] : headers) request.setRawHeader(name, value);
    if (!contentType.isEmpty()) request.setHeader(QNetworkRequest::ContentTypeHeader, contentType);
    request.setTransferTimeout(timeoutMs);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferNetwork);

    std::unique_ptr<QNetworkReply, void (*)(QNetworkReply *)> reply(
        m_network.sendCustomRequest(request, verb, body), [](QNetworkReply *r) { r->deleteLater(); });
    co_await reply.get();

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray data = reply->readAll();
    if (reply->error() != QNetworkReply::NoError && status == 0)
        throw HttpError(0, reply->errorString());
    if (status < 200 || status >= 300) {
        QString message = QStringLiteral("HTTP %1").arg(status);
        if (!data.isEmpty() && data.size() < 300) message += ": " + QString::fromUtf8(data).trimmed();
        throw HttpError(status, message);
    }
    co_return data;
}

QCoro::Task<QByteArray> Http::get(QUrl url, Headers headers, int timeoutMs)
{
    const int keep = keepSeconds(url);
    const QString kept = keep > 0 ? keptFile(url) : QString();
    if (keep > 0) {
        const QFileInfo info(kept);
        if (info.exists() && info.lastModified().secsTo(QDateTime::currentDateTime()) < keep) {
            QFile file(kept);
            if (file.open(QIODevice::ReadOnly)) co_return file.readAll();
        }
    }
    QByteArray data;
    try {
        data = co_await send("GET", url, {}, {}, headers, timeoutMs);
    } catch (const HttpError &e) {
        // Offline or failing: an older kept copy beats nothing.
        QFile file(kept);
        if (keep > 0 && e.code == 0 && file.open(QIODevice::ReadOnly)) co_return file.readAll();
        throw;
    }
    if (keep > 0) {
        QSaveFile file(kept);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(data);
            file.commit();
        }
    }
    co_return data;
}

QCoro::Task<QJsonDocument> Http::getJson(QUrl url, Headers headers, int timeoutMs)
{
    const QByteArray data = co_await get(url, headers, timeoutMs);
    QJsonParseError error{};
    QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError) throw HttpError(200, QStringLiteral("Unexpected response: ") + error.errorString());
    co_return doc;
}

QCoro::Task<QByteArray> Http::post(QUrl url, QByteArray body, QByteArray contentType, Headers headers, int timeoutMs)
{
    co_return co_await send("POST", url, body, contentType, headers, timeoutMs);
}

QCoro::Task<QJsonDocument> Http::postJson(QUrl url, QJsonDocument body, Headers headers, int timeoutMs)
{
    const QByteArray data = co_await post(url, body.toJson(QJsonDocument::Compact), "application/json", headers, timeoutMs);
    QJsonParseError error{};
    QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError) throw HttpError(200, QStringLiteral("Unexpected response: ") + error.errorString());
    co_return doc;
}

QCoro::Task<int> Http::head(QUrl url, int timeoutMs)
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", userAgent());
    request.setTransferTimeout(timeoutMs);
    std::unique_ptr<QNetworkReply, void (*)(QNetworkReply *)> reply(m_network.head(request), [](QNetworkReply *r) { r->deleteLater(); });
    co_await reply.get();
    co_return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}
