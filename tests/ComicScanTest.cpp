#include "ComicScan.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

namespace {
void touch(const QString &path)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) f.write("x");
}

QStringList titles(const ComicSeries &s)
{
    QStringList out;
    for (const ComicBook &b : s.books) out.append(b.title);
    return out;
}
}

class ComicScanTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void findsChapterNumbers()
    {
        QCOMPARE(ComicScan::numberIn("One Piece - Chapter 1045.cbz"), QVariant(1045.0));
        QCOMPARE(ComicScan::numberIn("Vol 3 Ch 20.5"), QVariant(20.5));
        QCOMPARE(ComicScan::numberIn("Capítulo 7"), QVariant(7.0));
        QCOMPARE(ComicScan::numberIn("Saga #12"), QVariant(12.0));
        QCOMPARE(ComicScan::numberIn("c003"), QVariant(3.0));
        QCOMPARE(ComicScan::numberIn("Episode 4,5"), QVariant(4.5));
        QCOMPARE(ComicScan::numberIn("Issue 2 (2019)"), QVariant(2.0));
        QCOMPARE(ComicScan::numberIn("12"), QVariant(12.0));
        QVERIFY(!ComicScan::numberIn("Prologue").isValid());
    }

    void buildsSeriesFromFolders()
    {
        QTemporaryDir root;
        // A series of files, numbered so that names alone would sort them wrong.
        touch(root.filePath("Webtoon/Webtoon - Chapter 10.cbz"));
        touch(root.filePath("Webtoon/Webtoon - Chapter 2.cbz"));
        touch(root.filePath("Webtoon/Webtoon - Chapter 1.5.cbr"));
        touch(root.filePath("Webtoon/notes.txt"));
        // A series whose chapters are folders of images.
        touch(root.filePath("Manga/Ch 2/01.jpg"));
        touch(root.filePath("Manga/Ch 1/01.png"));
        touch(root.filePath("Manga/Ch 1/02.png"));
        // A book on its own at the top, a folder of images on its own, and things to skip.
        touch(root.filePath("Oneshot.cb7"));
        touch(root.filePath("Artbook/1.webp"));
        touch(root.filePath(".hidden/Secret.cbz"));
        touch(root.filePath("Empty/readme.md"));

        const QList<ComicSeries> series = ComicScan::scan({root.path()});
        QStringList names;
        for (const ComicSeries &s : series) names.append(s.title);
        QCOMPARE(names, (QStringList{"Artbook", "Manga", "Oneshot", "Webtoon"}));

        const ComicSeries &webtoon = series[3];
        QCOMPARE(titles(webtoon), (QStringList{"Chapter 1.5", "Chapter 2", "Chapter 10"}));
        QVERIFY(webtoon.key.startsWith("folder:"));
        QVERIFY(webtoon.books[0].key.startsWith("file:"));

        QCOMPARE(titles(series[1]), (QStringList{"Ch 1", "Ch 2"}));
        QCOMPARE(series[2].books.size(), 1);
        QCOMPARE(series[2].key, series[2].books[0].key);
        QVERIFY(series[0].books[0].path.endsWith("Artbook"));
    }
};

QTEST_GUILESS_MAIN(ComicScanTest)
#include "ComicScanTest.moc"
