#include "WatchLog.h"

#include "Registry.h"

#include <QDate>
#include <QDateTime>
#include <QSet>

PIERR_REGISTER(Json::registerGadget<TitleTime>());

WatchLogRepository::WatchLogRepository(QObject *parent) : QObject(parent), m_store(QStringLiteral("watchlog.json"))
{
    connect(&m_store, &StoreBase::changed, this, &WatchLogRepository::changed);
}

void WatchLogRepository::add(Media::Type type, int tmdbId, const QString &title, const QString &poster, qint64 seconds)
{
    const QString day = QDate::currentDate().toString(Qt::ISODate);
    const QString key = Media::tmdb(type) + ":" + QString::number(tmdbId);
    m_store.update([&](WatchLog &log) {
        log.days[day] = log.days.value(day).toLongLong() + seconds;
        TitleTime t = log.titles.value(key, TitleTime{type, tmdbId, title, poster, 0, 0});
        t.title = title;
        if (!poster.isEmpty()) t.poster = poster;
        t.seconds += seconds;
        t.lastAt = QDateTime::currentMSecsSinceEpoch();
        log.titles.insert(key, t);
    });
}

void WatchLogRepository::merge(const WatchLog &other)
{
    m_store.update([&](WatchLog &log) {
        for (auto it = other.days.begin(); it != other.days.end(); ++it)
            log.days[it.key()] = std::max(log.days.value(it.key()).toLongLong(), it.value().toLongLong());
        for (auto it = other.titles.begin(); it != other.titles.end(); ++it) {
            auto mine = log.titles.find(it.key());
            if (mine == log.titles.end() || it->seconds > mine->seconds) log.titles.insert(it.key(), it.value());
        }
    });
}
