#pragma once

#include "Models.h"

#include <QHash>
#include <QJsonObject>
#include <QMap>

#include <QCoro/QCoroTask>

#include <optional>

class SettingsRepository;

using Params = QList<QPair<QString, QString>>;

/** TMDB's own API, used when the user saved a personal key in Settings. */
class TmdbApi
{
public:
    explicit TmdbApi(SettingsRepository *settings) : m_settings(settings) {}

    QCoro::Task<QList<MediaItem>> trending(QString type = QStringLiteral("all"), int page = 1);
    QCoro::Task<QList<MediaItem>> list(Media::Type type, QString path, int page = 1);
    QCoro::Task<QList<MediaItem>> discover(Media::Type type, Params params);
    QCoro::Task<QList<MediaItem>> search(QString query, int page = 1);
    QCoro::Task<QString> logo(Media::Type type, int id);
    QCoro::Task<QMap<int, QString>> genreNames();
    QCoro::Task<Details> details(Media::Type type, int id);
    /** A movie collection ("The Matrix Collection"), parts in release order. */
    QCoro::Task<std::optional<Saga>> collection(int id);
    QCoro::Task<Person> person(int id);
    QCoro::Task<QList<Episode>> season(int tvId, int number);

    /** A TMDB list entry as a MediaItem (null for adult titles or ones without a title). */
    static std::optional<MediaItem> toMediaItem(const QJsonObject &o, std::optional<Media::Type> forced);

private:
    QCoro::Task<QJsonObject> get(QString path, Params params = {});
    QString imageLanguages() const;
    QString bestLogo(const QJsonObject &images) const;

    SettingsRepository *m_settings;
    QHash<QString, Details> m_details;
    QHash<QString, QList<Episode>> m_seasons;
    QMap<int, QString> m_genres;
    QString m_genresLanguage;
};
