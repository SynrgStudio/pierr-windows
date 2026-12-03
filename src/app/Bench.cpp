#include "Bench.h"

#include "Native.h"
#include "Paths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJSEngine>
#include <QJsonDocument>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <QMouseEvent>
#include <QWheelEvent>

#include <algorithm>

Bench::Bench(QObject *parent) : QObject(parent) { m_clock.start(); }

Bench *Bench::instance()
{
    static Bench *bench = [] {
        auto b = new Bench(qApp);
        QJSEngine::setObjectOwnership(b, QJSEngine::CppOwnership);
        return b;
    }();
    return bench;
}

void Bench::watch(QQuickWindow *window)
{
    m_window = window;
    // Both run on the render thread.
    connect(window, &QQuickWindow::beforeSynchronizing, this, [this] {
        // The GUI thread is blocked here, so the window's size is stable.
        std::lock_guard l(m_lock);
        if (!m_resizeName.isEmpty() && m_window->size() != m_resizeFrom) m_resizeSeen = true;
    }, Qt::DirectConnection);
    connect(window, &QQuickWindow::frameSwapped, this, [this] {
        const double t = m_clock.nsecsElapsed() / 1e6;
        std::lock_guard l(m_lock);
        if (m_counting && m_lastSwap >= 0) m_frames.push_back(t - m_lastSwap);
        m_lastSwap = t;
        if (m_resizeSeen.exchange(false) && !m_resizeName.isEmpty()) {
            const QString name = m_resizeName;
            const double ms = Native::msSinceProcessStart() - m_resizeStart;
            m_resizeName.clear();
            QMetaObject::invokeMethod(this, [this, name, ms] { mark(name, QString::number(ms, 'f', 0) + " ms"); });
        }
    }, Qt::DirectConnection);
}

double Bench::now() const { return Native::msSinceProcessStart(); }

double Bench::cpuMs() const { return Native::processCpuMs(); }

void Bench::mark(const QString &name, const QVariant &value)
{
    if (m_marks.contains(name)) return;
    m_marks[name] = value.isValid() ? QJsonValue::fromVariant(value) : QJsonValue(QString::number(now(), 'f', 0) + " ms");
    qInfo().noquote() << "mark" << name << m_marks[name].toVariant().toString();
}

void Bench::markMemory(const QString &name)
{
    m_marks[name] = QString("private %1 MB, working set %2 MB")
                        .arg(Native::privateMb(), 0, 'f', 0)
                        .arg(Native::workingSetMb(), 0, 'f', 0);
}

void Bench::startFrames()
{
    std::lock_guard l(m_lock);
    m_frames.clear();
    m_lastSwap = -1;
    m_counting = true;
}

void Bench::stopFrames(const QString &name)
{
    QVector<double> frames;
    {
        std::lock_guard l(m_lock);
        m_counting = false;
        frames.swap(m_frames);
    }
    if (frames.isEmpty()) {
        m_marks[name] = "no frames";
        return;
    }
    double sum = 0;
    for (double f : frames) sum += f;
    const double worst = *std::max_element(frames.begin(), frames.end());
    const auto slow = std::count_if(frames.begin(), frames.end(), [](double f) { return f > 20; });
    m_marks[name] = QString("%1 frames, avg %2 ms, worst %3 ms, %4 over 20 ms")
                        .arg(frames.size())
                        .arg(sum / frames.size(), 0, 'f', 1)
                        .arg(worst, 0, 'f', 1)
                        .arg(slow);
}

void Bench::armResize(const QString &name)
{
    if (!m_window) return;
    std::lock_guard l(m_lock);
    m_resizeName = name;
    m_resizeFrom = m_window->size();
    m_resizeStart = Native::msSinceProcessStart();
    m_resizeSeen = false;
}

static QString dataDir() { return Paths::data(); }

void Bench::capture(const QString &file)
{
    if (!m_window) return;
    m_window->grabWindow().save(dataDir() + "/" + file);
}

void Bench::click(qreal x, qreal y)
{
    if (!m_window) return;
    const QPointF local(x, y), global = m_window->mapToGlobal(local);
    QMouseEvent press(QEvent::MouseButtonPress, local, local, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(m_window, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, local, local, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(m_window, &release);
}

void Bench::wheel(qreal x, qreal y, int notches)
{
    if (!m_window) return;
    const QPointF local(x, y);
    QWheelEvent event(local, m_window->mapToGlobal(local), QPoint(), QPoint(0, notches * 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(m_window, &event);
}

void Bench::move(qreal x, qreal y)
{
    if (!m_window) return;
    const QPointF local(x, y);
    QMouseEvent event(QEvent::MouseMove, local, local, m_window->mapToGlobal(local), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(m_window, &event);
}

QPointF Bench::center(const QString &objectName, QQuickItem *within) const
{
    if (!m_window) return {};
    QList<QQuickItem *> pending{within ? within : m_window->contentItem()};
    while (!pending.isEmpty()) {
        QQuickItem *item = pending.takeFirst();
        if (item->objectName() == objectName) {
            const QPointF c = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
            if (c.x() >= 0 && c.y() >= 0 && c.x() < m_window->width() && c.y() < m_window->height()) return c;
        }
        pending.append(item->childItems());
    }
    return {-1, -1};
}

void Bench::finish()
{
    QFile out(dataDir() + "/bench.json");
    if (out.open(QIODevice::WriteOnly)) out.write(QJsonDocument(m_marks).toJson());
    out.close();
    QTimer::singleShot(0, qApp, &QCoreApplication::quit);
}
