#include "ComicArchive.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <archive.h>
#include <archive_entry.h>

namespace {
using Entries = QList<QPair<QString, QByteArray>>;

/** Writes [entries] into an archive of [format] ("zip", "7zip" or "ustar") with libarchive. */
bool writeArchive(const QString &path, const char *format, const Entries &entries)
{
    struct archive *a = archive_write_new();
    archive_write_set_format_by_name(a, format);
    if (archive_write_open_filename(a, QFile::encodeName(path).constData()) != ARCHIVE_OK) return false;
    for (const auto &[name, data] : entries) {
        struct archive_entry *entry = archive_entry_new();
        archive_entry_set_pathname_utf8(entry, name.toUtf8().constData());
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, data.size());
        archive_write_header(a, entry);
        archive_write_data(a, data.constData(), size_t(data.size()));
        archive_entry_free(entry);
    }
    const bool ok = archive_write_close(a) == ARCHIVE_OK;
    archive_write_free(a);
    return ok;
}

/** A messy comic: pages out of order, in a folder, among things that aren't pages. */
const Entries kBook{
    {"ch/10.jpg", "page ten"},
    {"ch/2.jpg", "page two"},
    {"ch/1.png", "page one"},
    {"__MACOSX/ch/._1.png", "resource fork"},
    {"ch/.hidden.jpg", "hidden"},
    {"ComicInfo.xml", "<ComicInfo><Series>Test</Series></ComicInfo>"},
    {"notes.txt", "not a page"},
};
}

class ComicArchiveTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void sortsLikePeopleNumber()
    {
        QStringList names{"Chapter 10", "chapter 2", "Chapter 1.5", "Chapter 1"};
        ComicArchive::naturalSort(names);
        QCOMPARE(names, (QStringList{"Chapter 1", "Chapter 1.5", "chapter 2", "Chapter 10"}));
    }

    void listsPagesOfEachFormat_data()
    {
        QTest::addColumn<QString>("format");
        QTest::addColumn<QString>("suffix");
        QTest::newRow("cbz") << "zip" << "cbz";
        QTest::newRow("cb7") << "7zip" << "cb7";
        QTest::newRow("cbt") << "ustar" << "cbt";
    }
    void listsPagesOfEachFormat()
    {
        QFETCH(QString, format);
        QFETCH(QString, suffix);
        QTemporaryDir dir;
        const QString path = dir.filePath("book." + suffix);
        QVERIFY(writeArchive(path, format.toLatin1().constData(), kBook));
        QVERIFY(ComicArchive::isComicFile(path));
        const auto listing = ComicArchive::list(path);
        QCOMPARE(listing.error, QString());
        QCOMPARE(listing.pages, (QStringList{"ch/1.png", "ch/2.jpg", "ch/10.jpg"}));
        QVERIFY(listing.comicInfo.contains("<Series>Test</Series>"));
    }

    void extractsInReadingOrder()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("book.cbz");
        QVERIFY(writeArchive(path, "zip", kBook));
        const auto listing = ComicArchive::list(path);
        QList<int> landed;
        const QString error = ComicArchive::extract(path, listing, dir.filePath("pages"), [&](int page) {
            landed.append(page);
            return true;
        });
        QCOMPARE(error, QString());
        std::sort(landed.begin(), landed.end());
        QCOMPARE(landed, (QList<int>{0, 1, 2}));
        QCOMPARE(QDir(dir.filePath("pages")).entryList(QDir::Files), (QStringList{"0001.png", "0002.jpg", "0003.jpg"}));
        QFile third(dir.filePath("pages/0003.jpg"));
        QVERIFY(third.open(QIODevice::ReadOnly));
        QCOMPARE(third.readAll(), QByteArray("page ten"));
    }

    void stopsWhenAsked()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("book.cbz");
        QVERIFY(writeArchive(path, "zip", kBook));
        int calls = 0;
        ComicArchive::extract(path, ComicArchive::list(path), dir.filePath("pages"), [&](int) { return ++calls < 1; });
        QCOMPARE(calls, 1);
    }

    void readsFolders()
    {
        QTemporaryDir dir;
        for (const QString name : {"10.webp", "2.jpg", "1.png", "cover.txt", ".thumb.jpg"}) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(name.toUtf8());
        }
        const auto listing = ComicArchive::list(dir.path());
        QCOMPARE(listing.pages, (QStringList{"1.png", "2.jpg", "10.webp"}));
        QCOMPARE(ComicArchive::firstPage(dir.path()), QByteArray("1.png"));
    }

    void givesTheFirstPageForCovers()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("book.cb7");
        QVERIFY(writeArchive(path, "7zip", kBook));
        QCOMPARE(ComicArchive::firstPage(path), QByteArray("page one"));
    }

    void opensRar4AndRar5()
    {
        for (const QString name : {"rar4.rar", "rar5.rar"}) {
            const auto listing = ComicArchive::list(QStringLiteral(PIERR_TEST_DATA "/") + name);
            QVERIFY2(listing.error.isEmpty(), qPrintable(name + ": " + listing.error));
        }
    }

    void reportsBrokenFiles()
    {
        QTemporaryDir dir;
        QFile f(dir.filePath("broken.cbz"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("PK\x03\x04 not really a zip");
        f.close();
        QVERIFY(!ComicArchive::list(f.fileName()).error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(ComicArchiveTest)
#include "ComicArchiveTest.moc"
