#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <functional>

/**
 * A comic book on disk: a CBZ/ZIP, CBR/RAR (4 and 5), CB7/7Z or CBT/TAR file (through libarchive),
 * or a folder of images. Its pages are its images in natural order ("2.jpg" before "10.jpg");
 * folders inside the archive count, files starting with "." and __MACOSX don't.
 */
namespace ComicArchive {
/** A comic book file, by its extension. */
bool isComicFile(const QString &path);
/** An image the reader can show, by its extension. */
bool isImage(const QString &name);
/** Sorts names the way people number pages and chapters ("Chapter 2" before "Chapter 10"). */
void naturalSort(QStringList &names);

struct Listing
{
    /** Page names in reading order: paths inside the archive, or file names in the folder. */
    QStringList pages;
    /** ComicInfo.xml, if the book has one. */
    QByteArray comicInfo;
    /** Why it couldn't be read; empty when it could. */
    QString error;
};
/** Reads the list of pages (and ComicInfo.xml) without extracting anything. */
Listing list(const QString &path);

/**
 * Writes every page of an archive into [dir] as 0001.jpg, 0002.png…, numbered in reading order
 * ([listing] from list()), calling [onPage] with the page index as each one lands; it returns false
 * to stop. Returns the error, or an empty string.
 */
QString extract(const QString &path, const Listing &listing, const QString &dir, const std::function<bool(int page)> &onPage);

/** The bytes of the first page, for a cover; empty if there is none. */
QByteArray firstPage(const QString &path);

/** The file name a page gets when extracted: its number and its own extension. */
QString pageFileName(int index, const QString &name);
}
