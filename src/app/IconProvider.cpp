#include "IconProvider.h"

#include <QFile>
#include <QHash>
#include <QMutex>
#include <QPainter>
#include <QSvgRenderer>

QImage IconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QString name = id.section('?', 0, 0);
    const QString color = id.section('?', 1, 1);
    static QMutex lock;
    static QHash<QString, QByteArray> sources;
    QByteArray svg;
    {
        QMutexLocker locker(&lock);
        auto it = sources.find(name);
        if (it == sources.end()) {
            QFile file(":/qt/qml/Pierr/icons/" + name + ".svg");
            it = sources.insert(name, file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray());
        }
        svg = *it;
    }
    if (!color.isEmpty()) svg.replace("#F4F6FA", color.toLatin1());
    QSvgRenderer renderer(svg);
    const QSize out = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(24, 24);
    QImage image(out, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    renderer.render(&painter);
    if (size) *size = out;
    return image;
}
