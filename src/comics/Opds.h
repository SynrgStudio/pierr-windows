#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>
#include <QVariantMap>

/**
 * OPDS 1.2 catalogs (Atom feeds), what Komga, Kavita, Calibre-Web and Suwayomi serve: folders to go
 * into, books to download, and books to read page by page (the Page Streaming Extension, PSE).
 * Links are made absolute against the feed's own address.
 */
namespace Opds {
struct Entry
{
    QString id;
    QString title;
    QString author;
    QString summary;
    /** A folder: the feed it opens. */
    QUrl navigation;
    QUrl cover;
    /** Downloads: {href, type}, best first. */
    QList<QPair<QUrl, QString>> acquisitions;
    /** PSE: a page's URL, with {pageNumber} (from 0) and maybe {maxWidth} in it; and the count. */
    QString stream;
    int pages = 0;
    int lastRead = -1;
    /** A book whose links are in an entry of its own (Suwayomi's chapters): fetched when opened. */
    QUrl detail;

    bool isBook() const { return !stream.isEmpty() || !acquisitions.isEmpty() || !detail.isEmpty(); }
    QVariantMap toMap() const;
};

struct Feed
{
    QString title;
    /** The feed's own picture (a series' cover over its chapters). */
    QUrl cover;
    QList<Entry> entries;
    QUrl next;
    /** A search: an Atom URL with {searchTerms}, or an OpenSearch description to fetch first. */
    QString searchTemplate;
    QUrl searchDescription;
    QString error;
};

/** Reads a feed; [base] is where it came from. */
Feed parse(const QByteArray &xml, const QUrl &base);
/** The search URL template in an OpenSearch description (the Atom one), absolute. */
QString searchTemplateIn(const QByteArray &openSearch, const QUrl &base);
/** A page's URL from the PSE template. */
QUrl pageUrl(const QString &streamTemplate, int page, int maxWidth = 2400);
/** The extension a downloaded book is saved with, from its type or its URL. */
QString extensionFor(const QString &type, const QUrl &url);
}
