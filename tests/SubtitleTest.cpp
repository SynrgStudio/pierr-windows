#include "IntroLearner.h"
#include "SubtitleFile.h"

#include <QtTest>

#include <optional>

/** The Kotlin app's SubtitleFileTest and the subtitle part of CastTest, with the same values. */
class SubtitleTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void readsSrt()
    {
        const auto cues = SubtitleFile::parse("1\n00:00:01,500 --> 00:00:03,000\n<i>Hello</i> there\n\n2\n00:01:02,000 --> 00:01:04,250\nTwo\nlines");
        QCOMPARE(cues.size(), 2);
        QCOMPARE(cues[0], (SubtitleCue{1'500, 3'000, "Hello there"}));
        QCOMPARE(cues[1].text, QString("Two\nlines"));
        QCOMPARE(cues[1].endMs, 64'250);
    }

    void readsVttWithoutHours()
    {
        QCOMPARE(SubtitleFile::parse("WEBVTT\n\n00:05.000 --> 00:07.000 align:start\nHi\n"), (QList<SubtitleCue>{{5'000, 7'000, "Hi"}}));
    }

    void readsAss()
    {
        const auto cues = SubtitleFile::parse("[Script Info]\nTitle: x\n\n[Events]\n"
            "Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n"
            "Dialogue: 0,0:00:02.50,0:00:04.00,Default,,0,0,0,,{\\an8}Top, with a comma\\NSecond line");
        QCOMPARE(cues, (QList<SubtitleCue>{{2'500, 4'000, "Top, with a comma\nSecond line"}}));
    }

    void decodesLatin1() { QCOMPARE(SubtitleFile::decode(QByteArray("Canci\xf3n")), QString::fromUtf8("Canción")); }

    void writesForTvs()
    {
        const QList<SubtitleCue> cues{{1'500, 3'250, "Hi"}};
        QCOMPARE(SubtitleFile::vtt(cues), QString("WEBVTT\n\n00:00:01.500 --> 00:00:03.250\nHi\n\n"));
        QCOMPARE(SubtitleFile::srt(cues), QString("1\n00:00:01,500 --> 00:00:03,250\nHi\n\n"));
    }

    void learnsAnIntroFromSeveralSkips()
    {
        std::optional<IntroSkip> learned;
        IntroLearner learner([&](IntroSkip s) { learned = s; });
        // Three double taps and a swipe, each starting where the last one landed.
        learner.onSeek(60'000, 70'000, 1'000);
        learner.onSeek(70'000, 80'000, 1'400);
        learner.onSeek(80'500, 90'000, 2'000);
        learner.onSeek(90'200, 145'000, 5'000);
        learner.finish();
        QVERIFY(learned);
        QCOMPARE(learned->startMs, 60'000);
        QCOMPARE(learned->lengthMs, 85'000);
    }

    void ignoresShortOrLateJumps()
    {
        std::optional<IntroSkip> learned;
        IntroLearner learner([&](IntroSkip s) { learned = s; });
        learner.onSeek(60'000, 70'000, 1'000); // 10 s: a double tap, not an intro
        learner.finish();
        learner.onSeek(20 * 60'000LL, 21 * 60'000LL, 30'000); // a minute, but at 20 minutes
        learner.finish();
        QVERIFY(!learned);
    }
};

QTEST_GUILESS_MAIN(SubtitleTest)
#include "SubtitleTest.moc"
