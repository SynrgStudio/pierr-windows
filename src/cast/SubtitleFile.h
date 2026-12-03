#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

/** One subtitle line on screen from [startMs] to [endMs]. */
struct SubtitleCue
{
    qint64 startMs = 0, endMs = 0;
    QString text;
    bool operator==(const SubtitleCue &) const = default;
};

/** Reads SRT, WebVTT and ASS/SSA files into plain cues (styling dropped), and writes SRT/VTT for TVs. */
namespace SubtitleFile {
/** UTF-8 when it decodes cleanly, else Windows-1252 (older subtitle files). */
QString decode(const QByteArray &bytes);
QList<SubtitleCue> parse(const QString &text);
QString srt(const QList<SubtitleCue> &cues);
QString vtt(const QList<SubtitleCue> &cues);
}
