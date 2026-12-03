#include "Opds.h"
#include "OpdsTestData.h"

#include <QtTest>

class OpdsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void readsAFeed()
    {
        const auto feed = Opds::parse(kFeed, QUrl("http://nas:25600/opds/v1.2/series/1"));
        QCOMPARE(feed.error, QString());
        QCOMPARE(feed.title, QString("Saga"));
        QCOMPARE(feed.next, QUrl("http://nas:25600/opds/v1.2/series/1?page=1"));
        QCOMPARE(feed.searchDescription, QUrl("http://nas:25600/opds/v1.2/search"));
        QCOMPARE(feed.entries.size(), 2);

        const auto &book = feed.entries[0];
        QVERIFY(book.isBook());
        QCOMPARE(book.author, QString("Brian K. Vaughan"));
        QCOMPARE(book.summary, QString("The first issue."));
        QCOMPARE(book.pages, 42);
        QCOMPARE(book.lastRead, 5);
        QCOMPARE(book.stream, QString("http://nas:25600/api/v1/books/1/pages/{pageNumber}?zero_based=true"));
        QCOMPARE(book.cover, QUrl("http://nas:25600/api/v1/books/1/thumbnail"));
        // The comic archive goes before the PDF.
        QCOMPARE(book.acquisitions[0].first, QUrl("http://nas:25600/api/v1/books/1/file"));
        QCOMPARE(Opds::extensionFor(book.acquisitions[0].second, book.acquisitions[0].first), QString("cbz"));

        const auto &folder = feed.entries[1];
        QVERIFY(!folder.isBook());
        QCOMPARE(folder.navigation, QUrl("http://nas:25600/opds/v1.2/series/volumes"));
    }

    void fillsTemplates()
    {
        QCOMPARE(Opds::pageUrl("http://nas/pages/{pageNumber}?w={maxWidth}", 3, 1600), QUrl("http://nas/pages/3?w=1600"));
        const QByteArray osd = kOpenSearch;
        QCOMPARE(Opds::searchTemplateIn(osd, QUrl("http://nas:25600/opds/v1.2/search")),
                 QString("http://nas:25600/opds/v1.2/books?search={searchTerms}"));
    }

    void namesDownloads()
    {
        QCOMPARE(Opds::extensionFor("application/x-cbr", QUrl("http://x/file")), QString("cbr"));
        QCOMPARE(Opds::extensionFor("application/octet-stream", QUrl("http://x/Book.CB7")), QString("cb7"));
        QCOMPARE(Opds::extensionFor("application/epub+zip", QUrl("http://x/b")), QString("epub"));
    }
};

QTEST_GUILESS_MAIN(OpdsTest)
#include "OpdsTest.moc"
