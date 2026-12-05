#include "ContinueModel.h"

#include "App.h"
#include "Async.h"
#include "Json.h"
#include "Strings.h"

#include <QDateTime>
#include <QJsonObject>
#include <QLocale>

ContinueModel::ContinueModel(QObject *parent) : QObject(parent)
{
    App &app = App::instance();
    connect(app.progress(), &ProgressRepository::changed, this, &ContinueModel::changed);
    connect(app.episodes(), &EpisodeCalendar::changed, this, &ContinueModel::changed);
    app.episodes()->refreshIfStale();
}

QVariantList ContinueModel::entries() const { return Json::toList(App::instance().progress()->inProgress()); }

QVariantList ContinueModel::recent() const
{
    App &app = App::instance();
    QList<CalendarEpisode> out;
    for (const CalendarEpisode &e : app.episodes()->data().recent) {
        const auto p = app.progress()->get(e.key());
        if (!(p && (p->finished() || p->positionMs > 0))) out.append(e);
    }
    return Json::toList(out);
}

QVariantList ContinueModel::upcoming() const { return Json::toList(App::instance().episodes()->data().upcoming); }

void ContinueModel::remove(const QVariantMap &map) { App::instance().removeFromContinue(map); }

void ContinueModel::markWatched(const QVariantMap &map)
{
    const ProgressEntry e = Json::fromObject<ProgressEntry>(QJsonObject::fromVariantMap(map));
    App::instance().marks().set({e.type, e.tmdbId, e.imdbId, e.title, e.poster, e.backdrop, {}}, {MarkVideo{e.season, e.episode, e.episodeTitle, e.still, {}}}, true);
}

void ContinueModel::downloadRest(const QVariantMap &map)
{
    const ProgressEntry e = Json::fromObject<ProgressEntry>(QJsonObject::fromVariantMap(map));
    App::instance().notice(Strings::get("downloads_rest_queued", {e.title}));
    Async::launch([e]() -> QCoro::Task<void> {
        bool queued = false;
        try {
            queued = co_await App::instance().autoDownloads().downloadRest(e);
        } catch (...) {
        }
        if (!queued) App::instance().notice(Strings::get("downloads_rest_no_source"));
    });
}

bool ContinueModel::hasDownload(const QString &key) const
{
    const auto d = App::instance().downloads()->get(key);
    return d && d->status != Download::Status::Failed;
}

void ContinueModel::rememberShow(const QVariantMap &map)
{
    const CalendarEpisode e = Json::fromObject<CalendarEpisode>(QJsonObject::fromVariantMap(map));
    MediaItem item;
    item.id = e.tmdbId;
    item.type = Media::Type::Tv;
    item.title = e.show;
    item.posterPath = e.poster;
    item.backdropPath = e.backdrop;
    App::instance().putPreview(item);
}

static QLocale appLocale() { return QLocale(Strings::instance().language()); }

QString ContinueModel::ago(double millis)
{
    const qint64 ms = qint64(millis);
    const qint64 minutes = (QDateTime::currentMSecsSinceEpoch() - ms) / 60'000;
    const QDate then = QDateTime::fromMSecsSinceEpoch(ms).date();
    const qint64 days = then.daysTo(QDate::currentDate());
    if (minutes < 1) return Strings::get("continue_just_now");
    if (minutes < 60) return Strings::get("continue_minutes_ago", {minutes});
    if (days == 0) return Strings::get("continue_hours_ago", {minutes / 60});
    if (days == 1) return Strings::get("continue_yesterday");
    if (days < 7) return Strings::plural("continue_days_ago", int(days), {days});
    return appLocale().toString(then, QLocale::ShortFormat);
}

QString ContinueModel::airLabel(double millis, bool released)
{
    const QDate date = QDateTime::fromMSecsSinceEpoch(qint64(millis)).date();
    const qint64 days = QDate::currentDate().daysTo(date);
    if (days == 0) return Strings::get(released ? "continue_aired_today" : "continue_airs_today");
    if (days == -1) return Strings::get("continue_aired_yesterday");
    if (days == 1) return Strings::get("continue_airs_tomorrow");
    const QLocale locale = appLocale();
    const QString day = days >= -6 && days <= 6 ? locale.dayName(date.dayOfWeek()) : locale.toString(date, "d MMM yyyy");
    return Strings::get(released ? "continue_aired_on" : "continue_airs_on", {day});
}
