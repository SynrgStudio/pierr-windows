#pragma once

#include <QString>
#include <QStringList>

/**
 * What people paste to add extension stores, made into the index URLs Suwayomi takes: several at
 * once (spaces, commas or lines between them), a store's GitHub page, a "tachiyomi://add-repo?url="
 * or "mihon://" link, or its repo.json or index.pb instead of index.min.json.
 */
namespace ExtensionStores {
QStringList indexUrls(const QString &text);
}
