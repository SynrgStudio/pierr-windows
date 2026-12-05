#pragma once

#include "Progress.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QVariant>

/**
 * "Download on…": the account's devices, and downloads one of them sends to another. No server of
 * its own: like SharedStream, each record is a hidden library item (type "other", removed, so
 * Stremio's clients don't show it) with its JSON in the name, since Stremio drops unknown fields
 * and refuses other collections.
 *
 * - `pierr-device:<device id>`: a Pierr install, `{"v":1,"name","platform","seen","accepts"}`;
 *   written when it changes and at most once a day otherwise.
 * - `pierr-send:<device id>:<progress key>`: a download for that device (Sent); the device queues
 *   it on its next pull and writes it back with `done`. One per device and video, so a new send
 *   replaces the old one and the records don't pile up.
 *
 * The rules and the format, apart from the network (DeviceLink). Same format as the Android app
 * (core/stremio/Devices.kt).
 */
namespace Devices {
inline const QString DevicePrefix = QStringLiteral("pierr-device:");
inline const QString SendPrefix = QStringLiteral("pierr-send:");
/** Devices not seen for this long drop out of "Download on…". */
constexpr qint64 ShownMs = 60LL * 24 * 3600'000;
constexpr qint64 CardRefreshMs = 24LL * 3600'000;
/** A send older than this is not started any more. */
constexpr qint64 SendWindowMs = 7LL * 24 * 3600'000;

/** A device's card in the account. [platform] is "android" or "windows". */
struct Card
{
    QString name, platform;
    qint64 seen = 0;
    bool accepts = true;
};

/** Another Pierr signed in to the same account. */
struct Device
{
    QString id, name, platform;
    qint64 seen = 0;
    bool computer() const { return platform == QLatin1String("windows"); }
};

/** A download sent to a device: the video, what to show for it, and the source. */
struct Sent
{
    /** The sending device's name. */
    QString from;
    qint64 at = 0;
    bool done = false;
    /** "movie" or "series", as Stremio. */
    QString type;
    int tmdbId = 0;
    QString imdbId;
    QVariant season, episode;
    QString title, episodeTitle, poster, backdrop, still;
    SavedStream stream;
};

/** Every device card in the library, by device id. */
QHash<QString, Card> cards(const QList<QJsonObject> &items);
/** The devices other than [me] that take downloads and were seen lately, newest first; of two
 *  with the same name (a reinstall leaves its old card behind), the newest. */
QList<Device> others(const QHash<QString, Card> &cards, const QString &me, qint64 now);
/** The downloads sent to [me] not started yet (not done, under a week old), with their item ids. */
QList<QPair<QString, Sent>> pending(const QList<QJsonObject> &items, const QString &me, qint64 now);
/** The library item of [id]'s card. */
QJsonObject cardItem(const QString &id, const Card &card, qint64 now);
/** The library item of a send, `pierr-send:<device id>:<progress key>`. */
QJsonObject sendItem(const QString &itemId, const Sent &sent, qint64 now);
/** The same video from the same place: the torrent and its file, or the link. */
bool sameSource(const SavedStream &a, const SavedStream &b);
}
