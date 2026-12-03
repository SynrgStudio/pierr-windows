#pragma once

#include "Http.h"

#include <QString>
#include <QUrl>

#include <functional>

/** Pages and books from a catalog server: fetched with its sign-in, kept out of the HTTP cache (the
 *  reader keeps them in its own). On the GUI thread; failures throw HttpError. */
namespace Remote {
QCoro::Task<QByteArray> get(QUrl url, Headers headers, int timeoutMs = 60'000);
/** Saves [url] to [path] (whole or not at all), telling [progress] the fraction done. */
QCoro::Task<void> download(QUrl url, Headers headers, QString path, std::function<void(double)> progress);
/** The extension an image's bytes call for ("jpg", "png", "webp", "gif"…). */
QString imageExtension(const QByteArray &bytes);
}
