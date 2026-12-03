#pragma once

#include "Opds.h"

#include <QCoro/QCoroTask>

#include <QJsonObject>
#include <QString>

/**
 * A Suwayomi server's GraphQL API, for what its OPDS catalog doesn't do: the extension stores the
 * user adds by hand, and installing, updating and removing extensions. Reading goes through OPDS.
 */
namespace Suwayomi {
/** Starts the Suwayomi on this computer first if [serverId] is it ("local"); other servers are as they are. */
QCoro::Task<void> wake(QString serverId);
/** Runs [query] on a server; returns its "data". Errors (HTTP or GraphQL) throw HttpError. */
QCoro::Task<QJsonObject> graphql(QString serverId, QString query, QJsonObject variables = {});
/**
 * A search in one of a server's sources (OPDS only searches its library), as a feed: each series
 * leads to its chapters' OPDS feed, and a next page if the source has one.
 */
QCoro::Task<Opds::Feed> searchSource(QString serverId, QString sourceId, QString query, int page);
}
