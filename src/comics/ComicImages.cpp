#include "ComicImages.h"

#include "ComicArchive.h"
#include "Paths.h"

#include <QBuffer>
#include <QCache>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QQuickTextureFactory>
#include <QRunnable>
#include <QThreadPool>
#include <QTimer>

#include <cmath>
#include <functional>
#include <future>

namespace {
QMutex idLock;
QHash<QString, QString> &paths()
{
    static QHash<QString, QString> map;
    return map;
}

QThreadPool &pool()
{
    static QThreadPool *p = [] {
        auto *pool = new QThreadPool;
        pool->setMaxThreadCount(4);
        return pool;
    }();
    return *p;
}

class Response : public QQuickImageResponse, public QRunnable
{
public:
    explicit Response(std::function<QImage()> job) : m_job(std::move(job)) { setAutoDelete(false); }
    void run() override
    {
        m_image = m_job();
        Q_EMIT finished();
    }
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }

private:
    std::function<QImage()> m_job;
    QImage m_image;
};

Response *start(std::function<QImage()> job)
{
    auto *r = new Response(std::move(job));
    pool().start(r);
    return r;
}

// Pages decoded at a width, whole; the slices are cut from them. Bounded by memory, newest kept.
QMutex pageLock;
QCache<QString, QImage> &decoded()
{
    static QCache<QString, QImage> cache(320 * 1024); // KiB
    return cache;
}
QHash<QString, std::shared_future<QImage>> &decoding()
{
    static QHash<QString, std::shared_future<QImage>> map;
    return map;
}

QImage decodePage(const QString &path, int width)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize native = reader.size();
    if (native.isValid() && width < native.width())
        reader.setScaledSize(QSize(width, std::max(1, int(std::lround(double(native.height()) * width / native.width())))));
    QImage image = reader.read();
    return image.isNull() ? image : image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
}

QImage page(const QString &path, int width)
{
    const QString key = path + '|' + QString::number(width);
    std::shared_future<QImage> future;
    {
        QMutexLocker l(&pageLock);
        if (QImage *hit = decoded().object(key)) return *hit;
        auto it = decoding().constFind(key);
        if (it != decoding().constEnd()) {
            future = *it;
        } else {
            std::promise<QImage> promise;
            future = promise.get_future().share();
            decoding().insert(key, future);
            l.unlock();
            QImage image = decodePage(path, width);
            promise.set_value(image);
            l.relock();
            decoding().remove(key);
            if (!image.isNull()) decoded().insert(key, new QImage(image), std::max<qsizetype>(1, image.sizeInBytes() / 1024));
            return image;
        }
    }
    return future.get();
}

QString coverCacheFile(const QString &path)
{
    const QFileInfo info(path);
    const QByteArray key = (path + '|' + QString::number(info.size()) + '|' + QString::number(info.lastModified().toMSecsSinceEpoch())).toUtf8();
    return Paths::ensure(Paths::cache() + "/comics/covers") + "/" + QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex().left(20) + ".jpg";
}

constexpr int kCoverWidth = 360;

QImage cover(const QString &path)
{
    const QString cached = coverCacheFile(path);
    QImage image(cached);
    if (!image.isNull()) return image;
    QByteArray bytes = ComicArchive::firstPage(path);
    QBuffer buffer(&bytes);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    const QSize native = reader.size();
    if (native.isValid() && native.width() > kCoverWidth)
        reader.setScaledSize(QSize(kCoverWidth, std::max(1, native.height() * kCoverWidth / native.width())));
    image = reader.read();
    if (image.isNull()) return image;
    // A long strip's cover is its top, at the shape of a book cover.
    const int maxHeight = image.width() * 3 / 2;
    if (image.height() > maxHeight) image = image.copy(0, 0, image.width(), maxHeight);
    image.save(cached, "JPG", 86);
    return image;
}
}

namespace {
QMutex authLock;
QHash<QString, QByteArray> &auths()
{
    static QHash<QString, QByteArray> map;
    return map;
}

QImage fitTo(QImage image, const QSize &requested)
{
    if (!image.isNull() && requested.width() > 0 && requested.width() < image.width()) return image.scaledToWidth(requested.width(), Qt::SmoothTransformation);
    return image;
}

/** A picture from a server: from the cache, or fetched on the image thread's own network access. */
class RemoteResponse : public QQuickImageResponse
{
public:
    RemoteResponse(const QString &serverId, const QUrl &url, const QSize &requested) : m_requested(requested)
    {
        m_cached = Paths::ensure(Paths::cache() + "/comics/remote") + "/" + QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha1).toHex().left(24);
        if (QFileInfo::exists(m_cached)) {
            pool().start([this] { finish(QImage(m_cached)); });
            return;
        }
        m_request = QNetworkRequest(url);
        {
            QMutexLocker l(&authLock);
            const QByteArray auth = auths().value(serverId);
            if (!auth.isEmpty()) m_request.setRawHeader("Authorization", auth);
        }
        m_request.setTransferTimeout(30'000);
        fetch();
    }
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }

private:
    /**
     * Asks again after a failure, twice, a little later each time: Suwayomi's picture cache fails
     * now and then when many are asked for at once (and the next try finds it there).
     */
    void fetch()
    {
        static thread_local QNetworkAccessManager *network = new QNetworkAccessManager;
        QNetworkReply *reply = network->get(m_request);
        QObject::connect(reply, &QNetworkReply::finished, reply, [this, reply] {
            reply->deleteLater();
            const QByteArray bytes = reply->readAll();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (reply->error() != QNetworkReply::NoError || bytes.isEmpty()) {
                // A missing picture (404) won't appear by asking again.
                if (++m_tries < 3 && status != 404) {
                    QTimer::singleShot(m_tries * 900, reply->manager(), [this] { fetch(); });
                    return;
                }
                return finish({});
            }
            QSaveFile file(m_cached);
            if (file.open(QIODevice::WriteOnly)) {
                file.write(bytes);
                file.commit();
            }
            finish(QImage::fromData(bytes));
        });
    }
    void finish(const QImage &image)
    {
        m_image = fitTo(image, m_requested);
        Q_EMIT finished();
    }
    QSize m_requested;
    QString m_cached;
    QNetworkRequest m_request;
    int m_tries = 0;
    QImage m_image;
};
}

QString ComicImages::remoteUrl(const QString &serverId, const QString &url)
{
    if (url.isEmpty()) return {};
    // "<server>|<url>" (a server id never has a "|").
    return QStringLiteral("image://comicremote/") + QString::fromLatin1((serverId + '|' + url).toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

void ComicImages::setAuth(const QString &serverId, const QByteArray &authorization)
{
    QMutexLocker l(&authLock);
    auths().insert(serverId, authorization);
}

QQuickImageResponse *ComicRemoteProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    const QString decoded = QString::fromUtf8(QByteArray::fromBase64(id.toLatin1(), QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    const qsizetype cut = decoded.indexOf('|');
    return new RemoteResponse(decoded.left(cut), QUrl(decoded.mid(cut + 1)), requestedSize);
}

QString ComicImages::idFor(const QString &path)
{
    const QString id = QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex().left(24));
    QMutexLocker l(&idLock);
    paths().insert(id, path);
    return id;
}

QString ComicImages::pathOf(const QString &id)
{
    QMutexLocker l(&idLock);
    return paths().value(id);
}

int ComicImages::decodeWidth(int nativeWidth, int width) { return nativeWidth > 0 ? std::min(nativeWidth, width) : width; }

int ComicImages::slices(int nativeWidth, int nativeHeight, int width)
{
    if (nativeWidth <= 0 || nativeHeight <= 0) return 1;
    const int w = decodeWidth(nativeWidth, width);
    const int h = int(std::lround(double(nativeHeight) * w / nativeWidth));
    return std::max(1, (h + SliceHeight - 1) / SliceHeight);
}

QQuickImageResponse *ComicCoverProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    const QString path = ComicImages::pathOf(id);
    return start([path, requestedSize] {
        QImage image = path.isEmpty() ? QImage() : cover(path);
        if (!image.isNull() && requestedSize.width() > 0 && requestedSize.width() < image.width())
            image = image.scaledToWidth(requestedSize.width(), Qt::SmoothTransformation);
        return image;
    });
}

QQuickImageResponse *ComicPageProvider::requestImageResponse(const QString &id, const QSize &)
{
    const QStringList parts = id.split('/');
    const QString path = ComicImages::pathOf(parts.value(0));
    const int slice = parts.value(1).toInt();
    const int width = std::max(1, parts.value(2).toInt());
    return start([path, slice, width] {
        if (path.isEmpty()) return QImage();
        const QImage whole = page(path, width);
        if (whole.isNull()) return whole;
        const int top = slice * ComicImages::SliceHeight;
        if (top >= whole.height()) return QImage();
        if (top == 0 && whole.height() <= ComicImages::SliceHeight) return whole;
        return whole.copy(0, top, whole.width(), std::min(ComicImages::SliceHeight, whole.height() - top));
    });
}
