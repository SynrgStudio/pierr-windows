#pragma once

#include "Reading.h"

#include <QStringList>

#include <QCoro/QCoroTask>

#include <optional>

/** New chapters of the series the user follows, looked for on their servers. */
namespace ChapterUpdates {
/**
 * Every chapter [series] has now (their ids), or nullopt if its server didn't answer. A Suwayomi
 * series is asked to look at its source first (fetchChapters); an OPDS one is read page by page.
 */
QCoro::Task<std::optional<QStringList>> chapters(FollowedSeries series);
}
