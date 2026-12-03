#include "Remote.h"

#include <QDir>
#include <QFileInfo>
#include <QNetworkReply>
#include <QSaveFile>

#include <QCoro/QCoroNetworkReply>

#include <memory>

namespace {
QNetworkRequest request(const QUrl &url, const Headers &headers, int timeoutMs)
{
    QNetworkRequest r(url);
    r.setRawHeader("User-Agent", Http::userAgent());
    for (const auto &[name, value] : headers) r.setRawHeader(name, value);
    r.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    r.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    r.setTransferTimeout(timeoutMs);
    return r;
}

using Reply = std::unique_ptr<QNetworkReply, void (*)(QNetworkReply *)>;
Reply wrap(QNetworkReply *r) { return Reply(r, [](QNetworkReply *x) { x->deleteLater(); }); }

void check(QNetworkReply *r)
{
    const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (r->error() != QNetworkReply::NoError || status >= 400) throw HttpError(status, r->errorString());
}
}

QCoro::Task<QByteArray> Remote::get(QUrl url, Headers headers, int timeoutMs)
{
    Reply reply = wrap(Http::instance().network()->get(request(url, headers, timeoutMs)));
    co_await reply.get();
    check(reply.get());
    co_return reply->readAll();
}

QCoro::Task<void> Remote::download(QUrl url, Headers headers, QString path, std::function<void(double)> progress)
{
    QDir().mkpath(QFileInfo(path).path());
    Reply reply = wrap(Http::instance().network()->get(request(url, headers, 5 * 60'000)));
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) throw HttpError(0, out.errorString());
    QNetworkReply *r = reply.get();
    QObject::connect(r, &QNetworkReply::readyRead, r, [&out, r] { out.write(r->readAll()); });
    QObject::connect(r, &QNetworkReply::downloadProgress, r, [progress](qint64 done, qint64 total) {
        if (progress && total > 0) progress(double(done) / double(total));
    });
    co_await r;
    out.write(r->readAll());
    check(r);
    if (!out.commit()) throw HttpError(0, out.errorString());
}

QString Remote::imageExtension(const QByteArray &bytes)
{
    if (bytes.startsWith("\xFF\xD8")) return QStringLiteral("jpg");
    if (bytes.startsWith("\x89PNG")) return QStringLiteral("png");
    if (bytes.startsWith("RIFF") && bytes.mid(8, 4) == "WEBP") return QStringLiteral("webp");
    if (bytes.startsWith("GIF8")) return QStringLiteral("gif");
    if (bytes.startsWith("BM")) return QStringLiteral("bmp");
    return QStringLiteral("jpg");
}
