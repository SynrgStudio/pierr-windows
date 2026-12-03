#include "ExtensionStores.h"

#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

QStringList ExtensionStores::indexUrls(const QString &text)
{
    QStringList out;
    static const QRegularExpression separators(QStringLiteral("[\\s,;]+"));
    for (QString item : text.split(separators, Qt::SkipEmptyParts)) {
        // An app link: the store is its "url".
        if (item.startsWith(QLatin1String("tachiyomi://"), Qt::CaseInsensitive) || item.startsWith(QLatin1String("mihon://"), Qt::CaseInsensitive)) {
            item = QUrlQuery(QUrl(item)).queryItemValue(QStringLiteral("url"), QUrl::FullyDecoded);
            if (item.isEmpty()) continue;
        }
        if (!item.contains(QLatin1String("://"))) item.prepend(QLatin1String("https://"));
        QUrl url(item);
        const QStringList parts = url.path().split('/', Qt::SkipEmptyParts);
        if (url.host() == QLatin1String("github.com") || url.host() == QLatin1String("www.github.com")) {
            if (parts.size() >= 2 && (parts.size() == 2 || parts.value(2) == QLatin1String("tree"))) {
                // A store's page: its index is on the "repo" branch, as Mihon's stores publish it.
                url = QUrl(QStringLiteral("https://raw.githubusercontent.com/%1/%2/repo/index.min.json").arg(parts[0], parts[1].chopped(parts[1].endsWith(".git") ? 4 : 0)));
            } else if (parts.size() >= 4 && (parts[2] == QLatin1String("raw") || parts[2] == QLatin1String("blob"))) {
                // github.com/<owner>/<repo>/raw/<branch>/<file>
                url = QUrl(QStringLiteral("https://raw.githubusercontent.com/%1/%2/%3").arg(parts[0], parts[1], parts.mid(3).join('/')));
            }
        }
        QString index = url.toString();
        // The store's other files: what Suwayomi wants is the JSON index.
        static const QRegularExpression otherFile(QStringLiteral("/(repo\\.json|index\\.pb|index\\.json)$"));
        index.replace(otherFile, QStringLiteral("/index.min.json"));
        if (!index.endsWith(QLatin1String(".json"))) index += (index.endsWith('/') ? "" : "/") + QStringLiteral("index.min.json");
        if (!out.contains(index)) out.append(index);
    }
    return out;
}
