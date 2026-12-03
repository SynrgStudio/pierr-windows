#pragma once

#include <QList>
#include <QObject>
#include <QStringList>
#include <QVariant>

/** A chapter, issue or volume on disk: a comic file, or a folder of images. */
struct ComicBook
{
    Q_GADGET
    Q_PROPERTY(QString key MEMBER key)
    Q_PROPERTY(QString path MEMBER path)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(QVariant number MEMBER number)
    Q_PROPERTY(qint64 modified MEMBER modified)
public:
    bool operator==(const ComicBook &) const = default;
    /** "file:<path>": the key its reading progress is saved under. */
    QString key;
    QString path;
    QString title;
    /** The chapter or issue number found in its name; null without one. */
    QVariant number;
    qint64 modified = 0;
};

/** A folder of books, or a book on its own at the top of a library folder. */
struct ComicSeries
{
    Q_GADGET
    Q_PROPERTY(QString key MEMBER key)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(QString folder MEMBER folder)
    Q_PROPERTY(QList<ComicBook> books MEMBER books)
    Q_PROPERTY(qint64 modified MEMBER modified)
public:
    bool operator==(const ComicSeries &) const = default;
    /** "folder:<path>", or the book's own key when it stands alone. */
    QString key;
    QString title;
    QString folder;
    /** In reading order. */
    QList<ComicBook> books;
    /** The newest book's date. */
    qint64 modified = 0;
};

namespace ComicScan {
/** The series and books in [folders]: a folder of books is a series, a comic file or a folder of
 *  images is a book, and a book at the top of a library folder is a series of its own. */
QList<ComicSeries> scan(const QStringList &folders);
/** The chapter number in a file or folder name ("Chapter 12.5" → 12.5), if any. */
QVariant numberIn(const QString &name);
}
