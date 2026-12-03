#pragma once

#include <QQuickAsyncImageProvider>
#include <QString>

/**
 * Pictures for the reader, as QML image providers:
 * - image://comiccover/<id>: a book's first page, as a cover (cropped from the top when it's a long
 *   strip), kept in the cache;
 * - image://comicpage/<id>/<slice>/<width>: a page decoded at <width> pixels and cut into slices of
 *   SliceHeight, so a 20,000-pixel webtoon strip never becomes one texture bigger than the GPU takes.
 * Files are named by an id (idFor) so paths never travel inside URLs.
 */
namespace ComicImages {
constexpr int SliceHeight = 4096;
/** A short, stable id for a file, remembered so the providers can find it. */
QString idFor(const QString &path);
QString pathOf(const QString &id);
/** How many slices a page of [nativeSize] has at [width] (what QML lays out before loading). */
int slices(int nativeWidth, int nativeHeight, int width);
/** The width a page is decoded at: [width], but never wider than the page itself. */
int decodeWidth(int nativeWidth, int width);
/** image://comicremote/…: a picture on a catalog server, fetched with its sign-in and cached. */
QString remoteUrl(const QString &serverId, const QString &url);
/** The Authorization header a server's pictures are fetched with (empty: none). */
void setAuth(const QString &serverId, const QByteArray &authorization);
}

class ComicCoverProvider : public QQuickAsyncImageProvider
{
public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;
};

class ComicRemoteProvider : public QQuickAsyncImageProvider
{
public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;
};

class ComicPageProvider : public QQuickAsyncImageProvider
{
public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;
};
