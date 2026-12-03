#pragma once

#include <QString>

/** Where Pierr keeps things (the same places as the Compose version, so nothing is lost). */
namespace Paths {
/** Settings, progress, lists: small files that follow the user (%APPDATA%\Pierr). --bench and
 *  --tour use their own folder (PIERR_DATA names it). */
QString data();
/** Caches: HTTP, images, torrent pieces (%LOCALAPPDATA%\Pierr\cache, not roamed). */
QString cache();
/** Downloads unless the user picks another folder (Videos\Pierr). */
QString defaultDownloads();
/** Programs that ship next to pierr.exe (rqbit.exe). */
QString appDir();
/** Makes the folder if needed and returns it. */
QString ensure(const QString &dir);
}
