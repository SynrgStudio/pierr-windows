#pragma once

#include "Models.h"

#include <QHash>

#include <QCoro/QCoroTask>

#include <optional>

/**
 * Sagas and filmographies without a TMDB key: Wikidata knows which film series a movie is part of
 * and every film's TMDB id, with no key and no account. A movie can be in several series (a
 * trilogy and a wider franchise); the smallest one is the saga.
 */
class Wikidata
{
public:
    /** A saga's name in the language and its movies as TMDB ids, in release order. */
    struct SagaRef
    {
        QString name;
        QList<int> tmdbIds;
    };

    /** A title a person worked on: TMDB id, name (blank when Wikidata has none), and how known
     *  it is (the number of Wikipedia articles about it). */
    struct Work
    {
        Media::Type type;
        int tmdbId;
        QString title;
        QString year;
        int fame;
    };

    QCoro::Task<std::optional<SagaRef>> saga(QString imdbId, QString language);
    /** Everything [name] was in, found through the cast of the title the user came from
     *  ([titleImdb]), so two people with the same name aren't mixed up. */
    QCoro::Task<std::optional<QList<Work>>> filmography(QString titleImdb, QString name, QString language);

private:
    using Row = QHash<QString, QString>;
    QCoro::Task<std::optional<QList<Row>>> run(QString query);
};
