#pragma once

#include <QQuickImageProvider>

/**
 * "image://icon/<name>?<color>": icons/<name>.svg drawn in any color at the size asked for. The
 * SVGs are drawn in #F4F6FA, which is swapped for the color. QML uses it through Icon.qml.
 */
class IconProvider : public QQuickImageProvider
{
public:
    IconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
