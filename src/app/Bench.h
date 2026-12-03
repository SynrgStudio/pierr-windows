#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QSize>
#include <QVariant>
#include <QVector>

#include <atomic>
#include <mutex>

class QQuickItem;
class QQuickWindow;

/**
 * Timings for --bench (run it on the hidden desktop: scripts/hidden-desktop.ps1). Marks are in ms
 * since the process was created; everything goes to bench.json in the app's data folder. QML sees
 * it as `bench`.
 */
class Bench : public QObject
{
    Q_OBJECT
public:
    explicit Bench(QObject *parent = nullptr);
    static Bench *instance();

    void watch(QQuickWindow *window);

    Q_INVOKABLE void mark(const QString &name, const QVariant &value = {});
    Q_INVOKABLE double now() const;
    /** CPU time this process has used, in ms (all threads). */
    Q_INVOKABLE double cpuMs() const;
    Q_INVOKABLE void markMemory(const QString &name);
    /** Frame times between start and stop: count, average, worst, and frames over 20 ms. */
    Q_INVOKABLE void startFrames();
    Q_INVOKABLE void stopFrames(const QString &name);
    /** Time from now until the first frame drawn at a new window size. */
    Q_INVOKABLE void armResize(const QString &name);
    Q_INVOKABLE void capture(const QString &file);
    /** A left click at [x], [y] in the window, through Qt's real mouse event path. */
    Q_INVOKABLE void click(qreal x, qreal y);
    /** A turn of the wheel at [x], [y]: [notches] up (positive) or down (negative). */
    Q_INVOKABLE void wheel(qreal x, qreal y, int notches);
    /** The mouse moving to [x], [y] (for what shows on hover). */
    Q_INVOKABLE void move(qreal x, qreal y);
    /** The center, in window coordinates, of the first item named [objectName] that lies inside the
     *  window (shown or not), in [within] or the whole window; -1, -1 if there is none. */
    Q_INVOKABLE QPointF center(const QString &objectName, QQuickItem *within = nullptr) const;
    Q_INVOKABLE void finish();

private:
    QQuickWindow *m_window = nullptr;
    QJsonObject m_marks;
    std::mutex m_lock;
    QVector<double> m_frames;
    QElapsedTimer m_clock;
    double m_lastSwap = -1;
    bool m_counting = false;
    QString m_resizeName;
    QSize m_resizeFrom;
    double m_resizeStart = 0;
    std::atomic<bool> m_resizeSeen = false;
};
