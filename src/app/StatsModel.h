#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

/** The stats: time watched (the player's log) and finished titles (progress), this year or all time. */
class StatsModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool allTime READ allTime WRITE setAllTime NOTIFY changed)
    Q_PROPERTY(int year READ year CONSTANT)
    Q_PROPERTY(double seconds READ seconds NOTIFY changed)
    Q_PROPERTY(int movies READ movies NOTIFY changed)
    Q_PROPERTY(int episodes READ episodes NOTIFY changed)
    Q_PROPERTY(int series READ series NOTIFY changed)
    /** Seconds per month of the year (empty for all time). */
    Q_PROPERTY(QVariantList months READ months NOTIFY changed)
    /** The five most watched: {type, tmdbId, title, poster, seconds}. */
    Q_PROPERTY(QVariantList top READ top NOTIFY changed)
    /** The weekday with the most time, by name; "" without any. */
    Q_PROPERTY(QString busiestDay READ busiestDay NOTIFY changed)
    Q_PROPERTY(QStringList monthNames READ monthNames CONSTANT)
public:
    explicit StatsModel(QObject *parent = nullptr);

    bool allTime() const { return m_allTime; }
    void setAllTime(bool value);
    int year() const;
    double seconds() const { return double(m_seconds); }
    int movies() const { return m_movies; }
    int episodes() const { return m_episodes; }
    int series() const { return m_series; }
    QVariantList months() const { return m_months; }
    QVariantList top() const { return m_top; }
    QString busiestDay() const { return m_busiestDay; }
    QStringList monthNames() const;

    /** "45 min" or "12.5 h". */
    Q_INVOKABLE static QString formatTime(double seconds);

Q_SIGNALS:
    void changed();

private:
    void compute();

    bool m_allTime = false;
    qint64 m_seconds = 0;
    int m_movies = 0, m_episodes = 0, m_series = 0;
    QVariantList m_months, m_top;
    QString m_busiestDay;
};
