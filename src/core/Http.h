#pragma once

#include <QByteArray>
#include <QJsonDocument>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPair>
#include <QUrl>

#include <QCoro/QCoroTask>

#include <stdexcept>

/** A failed request: [code] is the HTTP status, or 0 when there was no answer. */
class HttpError : public std::runtime_error
{
public:
    HttpError(int code, const QString &message) : std::runtime_error(message.toStdString()), code(code), text(message) {}
    int code;
    QString text;
};

using Headers = QList<QPair<QByteArray, QByteArray>>;

/**
 * HTTP for the core, on the GUI thread's event loop (co_await, never blocking). Responses are
 * cached on disk the way the servers say; TMDB, catalogs, addon manifests and Wikidata are also
 * kept for a while whatever they say (they rarely change), like the Kotlin app's ApiCacheInterceptor.
 */
class Http : public QObject
{
    Q_OBJECT
public:
    static Http &instance();

    QCoro::Task<QByteArray> get(QUrl url, Headers headers = {}, int timeoutMs = 25'000);
    QCoro::Task<QJsonDocument> getJson(QUrl url, Headers headers = {}, int timeoutMs = 25'000);
    QCoro::Task<QByteArray> post(QUrl url, QByteArray body, QByteArray contentType, Headers headers = {}, int timeoutMs = 25'000);
    QCoro::Task<QJsonDocument> postJson(QUrl url, QJsonDocument body, Headers headers = {}, int timeoutMs = 25'000);
    /** A HEAD request's status code (0 without an answer). */
    QCoro::Task<int> head(QUrl url, int timeoutMs = 10'000);

    QNetworkAccessManager *network() { return &m_network; }
    /** The User-Agent the app sends ("Pierr/<version>"). */
    static QByteArray userAgent();

private:
    Http();
    QCoro::Task<QByteArray> send(QByteArray verb, QUrl url, QByteArray body, QByteArray contentType, Headers headers, int timeoutMs);
    static int keepSeconds(const QUrl &url);
    QString keptFile(const QUrl &url) const;

    QNetworkAccessManager m_network;
    QString m_keptDir;
};
