#pragma once

#include "Progress.h"

#include <QByteArray>
#include <QString>

/** What was dropped on the window (or opened with Pierr): a file, a folder or a magnet link. */
namespace Dropped {
enum class Kind { None, Video, Subtitle, Torrent, Comic };

struct Item
{
    Kind kind = Kind::None;
    /** The local file (video, subtitle, comic, .torrent). */
    QString path;
    /** The torrent: its hash, trackers and name. */
    SavedStream stream;
    QString title;
};

/** A dropped URL or path ("file:///…", "C:\…", "magnet:?…"). */
Item classify(const QString &text);

/** A magnet link's torrent: hash (hex, lowercase), trackers, name. Empty without a btih. */
SavedStream magnet(const QString &uri);

/** A .torrent file's info hash (hex, lowercase) and name; an empty hash if it isn't one. */
struct TorrentFile
{
    QString infoHash, name;
    QStringList trackers;
};
TorrentFile parseTorrent(const QByteArray &bytes);
}
