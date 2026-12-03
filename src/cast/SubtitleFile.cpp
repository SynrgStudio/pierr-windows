#include "SubtitleFile.h"

#include <QRegularExpression>
#include <QStringConverter>
#include <QStringDecoder>

#include <algorithm>
#include <optional>

namespace {
const QRegularExpression kTime(QStringLiteral(R"((?:(\d+):)?(\d{1,2}):(\d{2})[.,](\d{1,3}))"));
const QRegularExpression kArrow(QStringLiteral(R"(^\s*(\S+)\s*-->\s*(\S+))"));
const QRegularExpression kTags(QStringLiteral(R"(<[^>]+>|\{[^}]*\})"));

std::optional<qint64> time(const QString &value)
{
    const auto m = kTime.match(value);
    if (!m.hasMatch()) return std::nullopt;
    const QString frac = m.captured(4);
    const qint64 ms = frac.size() == 1 ? frac.toLongLong() * 100 : frac.size() == 2 ? frac.toLongLong() * 10 : frac.toLongLong();
    return (m.captured(1).toLongLong() * 3600 + m.captured(2).toLongLong() * 60 + m.captured(3).toLongLong()) * 1000 + ms;
}

QString clean(QString text)
{
    text.remove(kTags);
    QStringList lines;
    for (const QString &l : text.split('\n')) lines.append(l.trimmed());
    return lines.join('\n').trimmed();
}

QList<SubtitleCue> parseTimed(const QString &text)
{
    QList<SubtitleCue> cues;
    const QStringList lines = text.split('\n');
    int i = 0;
    while (i < lines.size()) {
        const auto m = kArrow.match(lines[i]);
        if (!m.hasMatch()) {
            ++i;
            continue;
        }
        const auto start = time(m.captured(1)), end = time(m.captured(2));
        ++i;
        QStringList body;
        while (i < lines.size() && !lines[i].trimmed().isEmpty()) body.append(lines[i++].trimmed());
        if (start && end) cues.append({*start, *end, clean(body.join('\n'))});
    }
    return cues;
}

QList<SubtitleCue> parseAss(const QString &text)
{
    QStringList fields = {"Layer", "Start", "End", "Style", "Name", "MarginL", "MarginR", "MarginV", "Effect", "Text"};
    QList<SubtitleCue> cues;
    bool inEvents = false;
    for (const QString &line : text.split('\n')) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith('[')) inEvents = trimmed.compare("[Events]", Qt::CaseInsensitive) == 0;
        if (!inEvents) continue;
        if (trimmed.startsWith("Format:")) {
            fields.clear();
            for (const QString &f : trimmed.mid(7).split(',')) fields.append(f.trimmed());
            continue;
        }
        if (!trimmed.startsWith("Dialogue:")) continue;
        // The text (last field) may hold commas.
        QStringList values = trimmed.mid(9).split(',');
        while (values.size() > fields.size()) values[fields.size() - 1] += "," + values.takeAt(fields.size());
        auto field = [&](const QString &name) { const int i = int(fields.indexOf(name)); return i >= 0 && i < values.size() ? values[i].trimmed() : QString(); };
        const auto start = time(field("Start")), end = time(field("End"));
        if (!start || !end) continue;
        QString body = field("Text");
        body.replace("\\N", "\n").replace("\\n", "\n").replace("\\h", " ");
        cues.append({*start, *end, clean(body)});
    }
    return cues;
}

QString stamp(qint64 ms, QChar separator)
{
    return QStringLiteral("%1:%2:%3%4%5").arg(ms / 3'600'000, 2, 10, QChar('0')).arg((ms / 60'000) % 60, 2, 10, QChar('0'))
        .arg((ms / 1000) % 60, 2, 10, QChar('0')).arg(separator).arg(ms % 1000, 3, 10, QChar('0'));
}
}

QString SubtitleFile::decode(const QByteArray &bytes)
{
    QStringDecoder utf8(QStringConverter::Utf8, QStringConverter::Flag::Stateless);
    QString text = utf8.decode(bytes);
    if (utf8.hasError()) {
        QStringDecoder latin("windows-1252");
        text = latin.isValid() ? latin.decode(bytes) : QString::fromLatin1(bytes);
    }
    if (text.startsWith(QChar(0xFEFF))) text.remove(0, 1);
    return text;
}

QList<SubtitleCue> SubtitleFile::parse(const QString &text)
{
    QString normalized = text;
    normalized.replace("\r\n", "\n").replace('\r', '\n');
    const bool ass = normalized.contains("[Events]") || normalized.contains("\nDialogue:") || normalized.startsWith("Dialogue:");
    QList<SubtitleCue> cues = ass ? parseAss(normalized) : parseTimed(normalized);
    cues.removeIf([](const SubtitleCue &c) { return c.text.trimmed().isEmpty() || c.endMs <= c.startMs; });
    std::stable_sort(cues.begin(), cues.end(), [](const SubtitleCue &a, const SubtitleCue &b) { return a.startMs < b.startMs; });
    return cues;
}

QString SubtitleFile::srt(const QList<SubtitleCue> &cues)
{
    QString out;
    for (int i = 0; i < cues.size(); ++i)
        out += QString::number(i + 1) + "\n" + stamp(cues[i].startMs, ',') + " --> " + stamp(cues[i].endMs, ',') + "\n" + cues[i].text + "\n\n";
    return out;
}

QString SubtitleFile::vtt(const QList<SubtitleCue> &cues)
{
    QString out = "WEBVTT\n\n";
    for (const SubtitleCue &c : cues) out += stamp(c.startMs, '.') + " --> " + stamp(c.endMs, '.') + "\n" + c.text + "\n\n";
    return out;
}
