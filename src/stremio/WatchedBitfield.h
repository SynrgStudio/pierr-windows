#pragma once

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QStringList>

/**
 * Which episodes of a series are watched, the way Stremio stores it in a library item's
 * `state.watched`: `{anchorVideoId}:{anchorLength}:{base64(zlib(bits))}`, one bit per video in
 * [videoIds] order (least significant bit first). The anchor is the last watched video and its
 * position + 1, so a list that grew (new episodes, specials) can be lined up again.
 * [videoIds] must be ordered like Stremio does it: by season, episode, then release date.
 */
class WatchedBitfield
{
public:
    static WatchedBitfield empty(const QStringList &videoIds);
    /** Reads Stremio's value against the current list of videos; anything unreadable is "nothing watched". */
    static WatchedBitfield parse(const QString &serialized, const QStringList &videoIds);

    bool get(const QString &videoId) const;
    void set(const QString &videoId, bool watched);
    QSet<QString> watched() const;
    QString serialize() const;

private:
    WatchedBitfield(QStringList videoIds, QByteArray bytes);
    bool bit(int i) const;
    void setBit(int i, bool value);

    QStringList m_ids;
    QByteArray m_bytes;
    QHash<QString, int> m_positions;
};
