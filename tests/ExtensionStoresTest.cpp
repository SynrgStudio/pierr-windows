#include "ExtensionStores.h"

#include <QtTest>

class ExtensionStoresTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void readsWhatPeoplePaste()
    {
        const QStringList urls = ExtensionStores::indexUrls(
            "github.com/owner/extensions\n"
            "https://github.com/owner2/mihon-extensions.git, "
            "https://github.com/owner3/manga-repo/raw/repo/index.pb "
            "tachiyomi://add-repo?url=https://raw.githubusercontent.com/owner4/x/repo/index.min.json "
            "https://raw.githubusercontent.com/owner5/y/repo/repo.json "
            "https://example.org/store/ "
            "https://raw.githubusercontent.com/owner4/x/repo/index.min.json");
        QCOMPARE(urls, (QStringList{
            "https://raw.githubusercontent.com/owner/extensions/repo/index.min.json",
            "https://raw.githubusercontent.com/owner2/mihon-extensions/repo/index.min.json",
            "https://raw.githubusercontent.com/owner3/manga-repo/repo/index.min.json",
            "https://raw.githubusercontent.com/owner4/x/repo/index.min.json",
            "https://raw.githubusercontent.com/owner5/y/repo/index.min.json",
            "https://example.org/store/index.min.json",
        }));
    }

    void ignoresEmptyText() { QVERIFY(ExtensionStores::indexUrls("  \n ").isEmpty()); }
};

QTEST_GUILESS_MAIN(ExtensionStoresTest)
#include "ExtensionStoresTest.moc"
