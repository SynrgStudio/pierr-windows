#pragma once

#include "Json.h"
#include "Paths.h"

#include <QFile>
#include <QJsonDocument>
#include <QObject>
#include <QSaveFile>
#include <QTimer>

#include <functional>

/** The signal side of a JsonStore (templates can't have Qt signals), and the list the app writes on exit. */
class StoreBase : public QObject
{
    Q_OBJECT
public:
    explicit StoreBase(QObject *parent = nullptr);
    ~StoreBase() override;
    /** Writes now, on this thread (the app is closing). */
    virtual void writeNow() = 0;
    static void writeAll();

Q_SIGNALS:
    void changed();
};

/**
 * A small persisted value: all of it in memory, written back as JSON (atomically, 300 ms after the
 * last change). The same files and format as the Kotlin app's JsonStore.
 */
template<class T>
class JsonStore : public StoreBase
{
public:
    JsonStore(const QString &fileName, T fallback = T{}, QObject *parent = nullptr)
        : StoreBase(parent), m_path(Paths::data() + "/" + fileName), m_value(std::move(fallback))
    {
        QFile file(m_path);
        if (file.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
            if (doc.isObject()) m_value = Json::fromObject<T>(doc.object());
        }
        m_timer.setSingleShot(true);
        m_timer.setInterval(300);
        QObject::connect(&m_timer, &QTimer::timeout, this, [this] { writeNow(); });
    }

    const T &value() const { return m_value; }

    void update(const std::function<void(T &)> &change)
    {
        change(m_value);
        m_timer.start();
        Q_EMIT changed();
    }

    void writeNow() override
    {
        m_timer.stop();
        QSaveFile file(m_path);
        if (!file.open(QIODevice::WriteOnly)) return;
        file.write(QJsonDocument(Json::toObject(m_value)).toJson(QJsonDocument::Compact));
        file.commit();
    }

private:
    QString m_path;
    T m_value;
    QTimer m_timer;
};
