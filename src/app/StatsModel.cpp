#include "StatsModel.h"

#include "App.h"
#include "Json.h"
#include "Strings.h"

#include <QDate>
#include <QDateTime>
#include <QLocale>
#include <QMap>
#include <QSet>

StatsModel::StatsModel(QObject *parent) : QObject(parent)
{
    connect(App::instance().watchLog(), &WatchLogRepository::changed, this, &StatsModel::compute);
    connect(App::instance().progress(), &ProgressRepository::changed, this, &StatsModel::compute);
    compute();
}

void StatsModel::setAllTime(bool value)
{
    if (value == m_allTime) return;
    m_allTime = value;
    compute();
}

int StatsModel::year() const { return QDate::currentDate().year(); }

void StatsModel::compute()
{
    App &app = App::instance();
    const int y = year();
    auto inRange = [&](const QDate &d) { return m_allTime || d.year() == y; };
    const WatchLog &log = app.watchLog()->value();

    m_seconds = 0;
    QVector<qint64> months(12, 0);
    QMap<int, qint64> byWeekday;
    for (auto it = log.days.begin(); it != log.days.end(); ++it) {
        const QDate d = QDate::fromString(it.key(), Qt::ISODate);
        if (!d.isValid() || !inRange(d)) continue;
        const qint64 s = it.value().toLongLong();
        m_seconds += s;
        if (d.year() == y) months[d.month() - 1] += s;
        byWeekday[d.dayOfWeek()] += s;
    }
    m_movies = m_episodes = 0;
    QSet<int> series;
    for (const ProgressEntry &e : app.progress()->all()) {
        if (!e.finished() || !inRange(QDateTime::fromMSecsSinceEpoch(e.updatedAt).date())) continue;
        if (e.type == Media::Type::Movie) ++m_movies;
        else {
            ++m_episodes;
            series.insert(e.tmdbId);
        }
    }
    m_series = int(series.size());
    m_months.clear();
    if (!m_allTime)
        for (qint64 s : months) m_months.append(double(s));
    QList<TitleTime> titles;
    for (const TitleTime &t : log.titles)
        if (m_allTime || QDateTime::fromMSecsSinceEpoch(t.lastAt).date().year() == y) titles.append(t);
    std::sort(titles.begin(), titles.end(), [](const TitleTime &a, const TitleTime &b) { return a.seconds > b.seconds; });
    m_top = Json::toList(titles.mid(0, 5));
    m_busiestDay.clear();
    qint64 best = 0;
    for (auto it = byWeekday.begin(); it != byWeekday.end(); ++it)
        if (it.value() > best) {
            best = it.value();
            m_busiestDay = QLocale(Strings::instance().language()).dayName(it.key());
        }
    Q_EMIT changed();
}

QStringList StatsModel::monthNames() const
{
    QStringList out;
    const QLocale locale(Strings::instance().language());
    for (int m = 1; m <= 12; ++m) out.append(locale.monthName(m, QLocale::ShortFormat));
    return out;
}

QString StatsModel::formatTime(double seconds)
{
    if (seconds < 3600) return QString::number(qint64(seconds) / 60) + " min";
    return QLocale(Strings::instance().language()).toString(seconds / 3600.0, 'f', 1) + " h";
}
