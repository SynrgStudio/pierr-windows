#include "Dropped.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>

namespace {
const QSet<QString> kVideo = {"mkv", "mp4", "avi", "m4v", "webm", "mov", "ts", "m2ts", "wmv", "flv", "mpg", "mpeg", "ogv", "3gp"};
const QSet<QString> kSubtitle = {"srt", "ass", "ssa", "vtt", "sub", "sup", "idx"};
const QSet<QString> kComic = {"cbz", "cbr", "cb7", "cbt"};

/** Where the bencoded value at [pos] ends (one past it), or -1 if it is broken. */
qsizetype skip(const QByteArray &b, qsizetype pos, int depth = 0)
{
    if (pos >= b.size() || depth > 64) return -1;
    const char c = b[pos];
    if (c == 'i') {
        const qsizetype end = b.indexOf('e', pos);
        return end < 0 ? -1 : end + 1;
    }
    if (c == 'l' || c == 'd') {
        ++pos;
        while (pos < b.size() && b[pos] != 'e') {
            pos = skip(b, pos, depth + 1);
            if (pos < 0) return -1;
        }
        return pos < b.size() ? pos + 1 : -1;
    }
    if (c >= '0' && c <= '9') {
        const qsizetype colon = b.indexOf(':', pos);
        if (colon < 0) return -1;
        bool ok = false;
        const qsizetype length = b.mid(pos, colon - pos).toLongLong(&ok);
        if (!ok || length < 0 || colon + 1 + length > b.size()) return -1;
        return colon + 1 + length;
    }
    return -1;
}

/** A bencoded string at [pos] (its text), or a null array. */
QByteArray string(const QByteArray &b, qsizetype pos)
{
    const qsizetype end = skip(b, pos);
    if (end < 0 || b[pos] < '0' || b[pos] > '9') return {};
    const qsizetype colon = b.indexOf(':', pos);
    return b.mid(colon + 1, end - colon - 1);
}

/** The value of [key] in the dictionary at [pos]: where it starts, or -1. */
qsizetype lookup(const QByteArray &b, qsizetype pos, const QByteArray &key)
{
    if (pos >= b.size() || b[pos] != 'd') return -1;
    ++pos;
    while (pos < b.size() && b[pos] != 'e') {
        const QByteArray k = string(b, pos);
        const qsizetype value = skip(b, pos);
        if (value < 0) return -1;
        if (k == key) return value;
        pos = skip(b, value);
        if (pos < 0) return -1;
    }
    return -1;
}

/** A base32 btih (32 characters) as hex. */
QString base32ToHex(const QString &text)
{
    static const QByteArray alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    QByteArray bytes;
    quint32 buffer = 0;
    int bits = 0;
    for (const QChar ch : text.toUpper()) {
        const qsizetype v = alphabet.indexOf(char(ch.toLatin1()));
        if (v < 0) return {};
        buffer = (buffer << 5) | quint32(v);
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            bytes.append(char((buffer >> bits) & 0xFF));
        }
    }
    return bytes.size() == 20 ? QString::fromLatin1(bytes.toHex()) : QString();
}
}

SavedStream Dropped::magnet(const QString &uri)
{
    SavedStream stream;
    const QString trimmed = uri.trimmed();
    if (!trimmed.startsWith(QLatin1String("magnet:?"), Qt::CaseInsensitive)) return stream;
    const QUrlQuery query(trimmed.mid(8));
    for (const auto &[key, value] : query.queryItems(QUrl::FullyDecoded)) {
        if (key == QLatin1String("xt") && value.startsWith(QLatin1String("urn:btih:"), Qt::CaseInsensitive)) {
            const QString hash = value.mid(9);
            if (hash.size() == 40) stream.infoHash = hash.toLower();
            else if (hash.size() == 32) stream.infoHash = base32ToHex(hash);
        } else if (key == QLatin1String("tr")) {
            stream.trackers.append(value);
        } else if (key == QLatin1String("dn")) {
            stream.filename = value;
        }
    }
    if (stream.infoHash.isEmpty()) return {};
    return stream;
}

Dropped::TorrentFile Dropped::parseTorrent(const QByteArray &bytes)
{
    TorrentFile out;
    const qsizetype info = lookup(bytes, 0, "info");
    if (info < 0) return out;
    const qsizetype end = skip(bytes, info);
    if (end < 0) return out;
    out.infoHash = QString::fromLatin1(QCryptographicHash::hash(bytes.mid(info, end - info), QCryptographicHash::Sha1).toHex());
    const qsizetype name = lookup(bytes, info, "name");
    if (name >= 0) out.name = QString::fromUtf8(string(bytes, name));
    const qsizetype announce = lookup(bytes, 0, "announce");
    if (announce >= 0) out.trackers.append(QString::fromUtf8(string(bytes, announce)));
    // announce-list: a list of tiers, each a list of trackers.
    qsizetype list = lookup(bytes, 0, "announce-list");
    if (list >= 0 && bytes[list] == 'l') {
        qsizetype tier = list + 1;
        while (tier < bytes.size() && bytes[tier] == 'l') {
            qsizetype t = tier + 1;
            while (t < bytes.size() && bytes[t] != 'e') {
                const QString tracker = QString::fromUtf8(string(bytes, t));
                if (!tracker.isEmpty() && !out.trackers.contains(tracker)) out.trackers.append(tracker);
                t = skip(bytes, t);
                if (t < 0) return out;
            }
            tier = skip(bytes, tier);
            if (tier < 0) break;
        }
    }
    return out;
}

Dropped::Item Dropped::classify(const QString &text)
{
    Item item;
    const QString trimmed = text.trimmed();
    if (trimmed.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive)) {
        item.stream = magnet(trimmed);
        if (item.stream.infoHash.isEmpty()) return {};
        item.kind = Kind::Torrent;
        item.title = item.stream.filename;
        return item;
    }
    const QUrl url(trimmed);
    const QString path = url.isLocalFile() ? url.toLocalFile() : trimmed;
    const QFileInfo info(path);
    if (!info.isFile()) return {};
    item.path = info.absoluteFilePath();
    item.title = info.completeBaseName();
    const QString ext = info.suffix().toLower();
    if (kVideo.contains(ext)) item.kind = Kind::Video;
    else if (kSubtitle.contains(ext)) item.kind = Kind::Subtitle;
    else if (kComic.contains(ext)) item.kind = Kind::Comic;
    else if (ext == QLatin1String("torrent")) item.kind = Kind::Torrent;
    return item;
}
