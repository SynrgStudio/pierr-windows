#include "WatchedBitfield.h"

#include <QtEndian>

namespace {
/**
 * zlib, as Java's Deflater writes it: qCompress without its 4-byte length header. qCompress gives
 * nothing for no bytes, where zlib (and Stremio) write an empty stream.
 */
QString pack(const QByteArray &bytes)
{
    if (bytes.isEmpty()) return QStringLiteral("eJwDAAAAAAE=");
    return QString::fromLatin1(qCompress(bytes, 6).mid(4).toBase64());
}

QByteArray unpack(const QString &text)
{
    const QByteArray zlib = QByteArray::fromBase64(text.toLatin1());
    if (zlib.isEmpty()) return {};
    // qUncompress wants the size first; a generous guess is fine (it is only a starting size).
    QByteArray withSize(4, '\0');
    qToBigEndian<quint32>(quint32(std::max<qsizetype>(1024, zlib.size() * 64)), withSize.data());
    return qUncompress(withSize + zlib);
}
}

WatchedBitfield::WatchedBitfield(QStringList videoIds, QByteArray bytes) : m_ids(std::move(videoIds)), m_bytes(std::move(bytes))
{
    for (int i = 0; i < m_ids.size(); ++i)
        if (!m_positions.contains(m_ids[i])) m_positions.insert(m_ids[i], i);
}

WatchedBitfield WatchedBitfield::empty(const QStringList &videoIds) { return WatchedBitfield(videoIds, QByteArray((videoIds.size() + 7) / 8, '\0')); }

bool WatchedBitfield::bit(int i) const
{
    const int index = i / 8;
    return index < m_bytes.size() && ((quint8(m_bytes[index]) >> (i % 8)) & 1) != 0;
}

void WatchedBitfield::setBit(int i, bool value)
{
    const int index = i / 8;
    if (index >= m_bytes.size()) m_bytes.append(QByteArray(index + 1 - m_bytes.size(), '\0'));
    const quint8 mask = quint8(1 << (i % 8));
    m_bytes[index] = char(value ? (quint8(m_bytes[index]) | mask) : (quint8(m_bytes[index]) & ~mask));
}

bool WatchedBitfield::get(const QString &videoId) const
{
    auto it = m_positions.constFind(videoId);
    return it != m_positions.constEnd() && bit(*it);
}

void WatchedBitfield::set(const QString &videoId, bool watched)
{
    auto it = m_positions.constFind(videoId);
    if (it != m_positions.constEnd()) setBit(*it, watched);
}

QSet<QString> WatchedBitfield::watched() const
{
    QSet<QString> out;
    for (int i = 0; i < m_ids.size(); ++i)
        if (bit(i)) out.insert(m_ids[i]);
    return out;
}

QString WatchedBitfield::serialize() const
{
    int last = 0;
    for (int i = std::max<int>(int(m_ids.size()), int(m_bytes.size()) * 8) - 1; i >= 0; --i)
        if (bit(i)) {
            last = i;
            break;
        }
    const QString anchor = last < m_ids.size() ? m_ids[last] : QStringLiteral("undefined");
    return anchor + ":" + QString::number(last + 1) + ":" + pack(m_bytes);
}

WatchedBitfield WatchedBitfield::parse(const QString &serialized, const QStringList &videoIds)
{
    if (serialized.trimmed().isEmpty()) return empty(videoIds);
    // The anchor id may contain ':' itself, so take the last two parts off the end.
    const QStringList parts = serialized.split(':');
    if (parts.size() < 3) return empty(videoIds);
    bool ok = false;
    const int anchorLength = parts[parts.size() - 2].toInt(&ok);
    if (!ok) return empty(videoIds);
    const QString anchorId = parts.mid(0, parts.size() - 2).join(':');
    QByteArray old = unpack(parts.last());
    if (old.isNull() && !parts.last().isEmpty()) return empty(videoIds);
    const int anchorIndex = int(videoIds.indexOf(anchorId));
    // Like Stremio: without the anchor nothing lines up.
    if (anchorIndex < 0) return empty(videoIds);
    const int offset = anchorLength - anchorIndex - 1;
    const int needed = int((videoIds.size() + 7) / 8);
    if (old.size() < needed) old.append(QByteArray(needed - old.size(), '\0'));
    WatchedBitfield previous(videoIds, old);
    if (offset == 0) return previous;
    WatchedBitfield shifted = empty(videoIds);
    for (int i = 0; i < videoIds.size(); ++i) {
        const int before = i + offset;
        if (before >= 0 && before < videoIds.size() && previous.bit(before)) shifted.setBit(i, true);
    }
    return shifted;
}
