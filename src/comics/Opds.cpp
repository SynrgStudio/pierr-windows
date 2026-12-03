#include "Opds.h"

#include "ComicArchive.h"

#include <QFileInfo>
#include <QVariantList>
#include <QXmlStreamReader>

namespace {
const QString kAcquisition = QStringLiteral("http://opds-spec.org/acquisition");
const QString kStream = QStringLiteral("http://vaemendis.net/opds-pse/stream");
const QString kPse = QStringLiteral("http://vaemendis.net/opds-pse/ns");

/** How much a download is worth: a comic archive beats a PDF or an EPUB the reader can't open. */
int rank(const QString &type, const QUrl &url)
{
    const QString ext = Opds::extensionFor(type, url);
    if (ext == QLatin1String("cbz") || ext == QLatin1String("zip")) return 0;
    if (ext == QLatin1String("cbr") || ext == QLatin1String("rar") || ext == QLatin1String("cb7") || ext == QLatin1String("7z")) return 1;
    if (ComicArchive::isComicFile("x." + ext)) return 2;
    return 9;
}

QUrl resolve(const QUrl &base, const QString &href) { return href.isEmpty() ? QUrl() : base.resolved(QUrl(href)); }

/** A template keeps its braces: QUrl would encode them. */
QString resolveTemplate(const QUrl &base, const QString &href)
{
    const QUrl url = base.resolved(QUrl(QString(href).replace('{', QLatin1String("%7B")).replace('}', QLatin1String("%7D"))));
    return url.toString(QUrl::FullyEncoded).replace(QLatin1String("%7B"), QLatin1String("{")).replace(QLatin1String("%7D"), QLatin1String("}"));
}
}

QVariantMap Opds::Entry::toMap() const
{
    QVariantList downloads;
    for (const auto &[href, type] : acquisitions) downloads.append(QVariantMap{{"href", href.toString()}, {"type", type}});
    return {{"id", id}, {"title", title}, {"author", author}, {"summary", summary}, {"navigation", navigation.toString()},
            {"cover", cover.toString()}, {"downloads", downloads}, {"stream", stream}, {"pages", pages}, {"lastRead", lastRead},
            {"book", isBook()}, {"readable", !stream.isEmpty() || !detail.isEmpty() || (!acquisitions.isEmpty() && rank(acquisitions[0].second, acquisitions[0].first) < 9)}};
}

Opds::Feed Opds::parse(const QByteArray &xml, const QUrl &base)
{
    Feed feed;
    QXmlStreamReader r(xml);
    Entry entry;
    bool inEntry = false, inAuthor = false;
    while (!r.atEnd()) {
        const auto token = r.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const auto name = r.name();
            const auto a = r.attributes();
            if (name == QLatin1String("entry")) {
                inEntry = true;
                entry = Entry{};
            } else if (name == QLatin1String("author")) {
                inAuthor = true;
            } else if (name == QLatin1String("name") && inAuthor && inEntry) {
                entry.author = r.readElementText().trimmed();
            } else if (name == QLatin1String("title")) {
                (inEntry ? entry.title : feed.title) = r.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
            } else if (name == QLatin1String("id") && inEntry) {
                entry.id = r.readElementText().trimmed();
            } else if ((name == QLatin1String("summary") || name == QLatin1String("content")) && inEntry && entry.summary.isEmpty()) {
                entry.summary = r.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
            } else if (name == QLatin1String("link")) {
                const QString rel = a.value("rel").toString();
                const QString type = a.value("type").toString();
                const QString href = a.value("href").toString();
                if (!inEntry) {
                    if (rel == QLatin1String("next")) feed.next = resolve(base, href);
                    else if (rel == QLatin1String("http://opds-spec.org/image/thumbnail") || (rel == QLatin1String("http://opds-spec.org/image") && feed.cover.isEmpty()))
                        feed.cover = resolve(base, href);
                    else if (rel == QLatin1String("search")) {
                        if (type.contains(QLatin1String("opensearchdescription"))) feed.searchDescription = resolve(base, href);
                        else if (href.contains(QLatin1String("{searchTerms}"))) feed.searchTemplate = resolveTemplate(base, href);
                    }
                    continue;
                }
                if (rel == kStream) {
                    entry.stream = resolveTemplate(base, href);
                    entry.pages = a.value(kPse, "count").toInt();
                    if (a.hasAttribute(kPse, "lastRead")) entry.lastRead = a.value(kPse, "lastRead").toInt();
                } else if (rel.startsWith(kAcquisition)) {
                    entry.acquisitions.append({resolve(base, href), type});
                } else if (rel == QLatin1String("http://opds-spec.org/image/thumbnail") || rel == QLatin1String("http://opds-spec.org/thumbnail")) {
                    entry.cover = resolve(base, href);
                } else if ((rel == QLatin1String("http://opds-spec.org/image") || rel == QLatin1String("http://opds-spec.org/cover")) && entry.cover.isEmpty()) {
                    entry.cover = resolve(base, href);
                } else if (type.contains(QLatin1String("type=entry")) && rel != QLatin1String("alternate")) {
                    // A link to the entry's own document: a book whose links are there.
                    entry.detail = resolve(base, href);
                } else if (type.contains(QLatin1String("atom+xml")) && rel != QLatin1String("alternate") && entry.navigation.isEmpty()) {
                    // "subsection", or a plain link to another catalog feed.
                    entry.navigation = resolve(base, href);
                }
            }
        } else if (token == QXmlStreamReader::EndElement) {
            if (r.name() == QLatin1String("author")) inAuthor = false;
            else if (r.name() == QLatin1String("entry")) {
                inEntry = false;
                std::stable_sort(entry.acquisitions.begin(), entry.acquisitions.end(),
                                 [](const auto &x, const auto &y) { return rank(x.second, x.first) < rank(y.second, y.first); });
                feed.entries.append(entry);
            }
        }
    }
    if (r.hasError() && feed.entries.isEmpty()) feed.error = r.errorString();
    return feed;
}

QString Opds::searchTemplateIn(const QByteArray &openSearch, const QUrl &base)
{
    QXmlStreamReader r(openSearch);
    QString fallback;
    while (!r.atEnd()) {
        if (!r.readNextStartElement() || r.name() != QLatin1String("Url")) continue;
        const QString type = r.attributes().value("type").toString();
        const QString tmpl = r.attributes().value("template").toString();
        if (type.contains(QLatin1String("atom+xml"))) return resolveTemplate(base, tmpl);
        if (fallback.isEmpty()) fallback = resolveTemplate(base, tmpl);
    }
    return fallback;
}

QUrl Opds::pageUrl(const QString &streamTemplate, int page, int maxWidth)
{
    QString url = streamTemplate;
    url.replace(QLatin1String("{pageNumber}"), QString::number(page)).replace(QLatin1String("{maxWidth}"), QString::number(maxWidth));
    // Pierr fetches pages ahead and keeps its own progress: a server that counts fetched pages as
    // read (Suwayomi) would mark the chapter read before it is.
    url.replace(QLatin1String("updateProgress=true"), QLatin1String("updateProgress=false"));
    return QUrl(url, QUrl::TolerantMode);
}

QString Opds::extensionFor(const QString &type, const QUrl &url)
{
    const QString t = type.toLower();
    if (t.contains(QLatin1String("cbz")) || t.contains(QLatin1String("comicbook+zip")) || t.contains(QLatin1String("application/zip"))) return QStringLiteral("cbz");
    if (t.contains(QLatin1String("cbr")) || t.contains(QLatin1String("comicbook-rar")) || t.contains(QLatin1String("rar"))) return QStringLiteral("cbr");
    if (t.contains(QLatin1String("cb7")) || t.contains(QLatin1String("7z"))) return QStringLiteral("cb7");
    if (t.contains(QLatin1String("pdf"))) return QStringLiteral("pdf");
    if (t.contains(QLatin1String("epub"))) return QStringLiteral("epub");
    const QString suffix = QFileInfo(url.path()).suffix().toLower();
    return suffix.isEmpty() ? QStringLiteral("cbz") : suffix;
}
