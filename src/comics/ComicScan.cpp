#include "ComicScan.h"

#include "ComicArchive.h"

#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>

namespace {
constexpr int kMaxDepth = 6;

QString key(const QString &kind, const QString &path) { return kind + ":" + QDir::toNativeSeparators(path); }

/** "One Piece - Chapter 012" in the series "One Piece": "Chapter 012". */
QString bookTitle(const QString &name, const QString &series)
{
    QString title = QString(name).replace('_', ' ').simplified();
    if (!series.isEmpty() && title.startsWith(series, Qt::CaseInsensitive) && title.size() > series.size() + 1) {
        const QString rest = title.mid(series.size()).trimmed();
        static const QRegularExpression lead(QStringLiteral(R"(^[-–—:,.\s]+)"));
        const QString trimmed = QString(rest).remove(lead);
        if (!trimmed.isEmpty()) title = trimmed;
    }
    return title;
}

struct Walk
{
    QString root;
    QMap<QString, ComicSeries> series;

    void add(const QString &seriesKey, const QString &seriesTitle, const QString &folder, const QFileInfo &book)
    {
        auto it = series.find(seriesKey);
        if (it == series.end()) it = series.insert(seriesKey, ComicSeries{seriesKey, seriesTitle, folder, {}, 0});
        const QString name = book.isDir() ? book.fileName() : book.completeBaseName();
        ComicBook b{key(QStringLiteral("file"), book.filePath()), QDir::toNativeSeparators(book.filePath()), bookTitle(name, seriesTitle),
                    ComicScan::numberIn(name), book.lastModified().toMSecsSinceEpoch()};
        it->modified = std::max(it->modified, b.modified);
        it->books.append(b);
    }

    /** A book in [dir]: on its own if [dir] is the library folder, else in [dir]'s series. */
    void addBook(const QString &dir, const QFileInfo &book)
    {
        if (QDir::cleanPath(dir) == QDir::cleanPath(root)) {
            const QString title = book.isDir() ? book.fileName() : book.completeBaseName();
            add(key(QStringLiteral("file"), book.filePath()), QString(title).replace('_', ' ').simplified(), {}, book);
        } else {
            add(key(QStringLiteral("folder"), dir), QFileInfo(dir).fileName(), QDir::toNativeSeparators(dir), book);
        }
    }

    void visit(const QString &dir, int depth)
    {
        const QFileInfoList entries = QDir(dir).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        bool images = false;
        QFileInfoList books, folders;
        for (const QFileInfo &e : entries) {
            if (e.fileName().startsWith('.')) continue;
            if (e.isDir()) folders.append(e);
            else if (ComicArchive::isComicFile(e.fileName())) books.append(e);
            else if (ComicArchive::isImage(e.fileName())) images = true;
        }
        // A folder of images (and nothing else that reads) is a book of its own: a chapter of the
        // folder it's in.
        if (images && books.isEmpty() && QDir::cleanPath(dir) != QDir::cleanPath(root)) {
            addBook(QFileInfo(dir).path(), QFileInfo(dir));
            return;
        }
        for (const QFileInfo &b : books) addBook(dir, b);
        if (depth < kMaxDepth)
            for (const QFileInfo &f : folders) visit(f.filePath(), depth + 1);
    }
};
}

QVariant ComicScan::numberIn(const QString &name)
{
    static const QRegularExpression marked(QStringLiteral(R"((?:ch(?:apter|ap)?|c(?=\d)|cap(?:[ií]tulo)?|ep(?:isode)?|issue|#|n[º°o]?\.?)\s*\.?\s*(\d+(?:[.,]\d+)?))"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression any(QStringLiteral(R"((\d+(?:[.,]\d+)?))"));
    auto toNumber = [](QString text) { return QVariant(text.replace(',', '.').toDouble()); };
    QRegularExpressionMatch last;
    for (auto it = marked.globalMatch(name); it.hasNext();) last = it.next();
    if (last.hasMatch()) return toNumber(last.captured(1));
    for (auto it = any.globalMatch(name); it.hasNext();) last = it.next();
    return last.hasMatch() ? toNumber(last.captured(1)) : QVariant();
}

QList<ComicSeries> ComicScan::scan(const QStringList &folders)
{
    QMap<QString, ComicSeries> all;
    for (const QString &folder : folders) {
        Walk walk{QDir::cleanPath(folder), {}};
        walk.visit(walk.root, 0);
        for (auto it = walk.series.begin(); it != walk.series.end(); ++it) all.insert(it.key(), it.value());
    }
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    QList<ComicSeries> out = all.values();
    for (ComicSeries &s : out)
        std::stable_sort(s.books.begin(), s.books.end(), [&](const ComicBook &a, const ComicBook &b) {
            // By number when both have one, else as people sort names.
            if (a.number.isValid() && b.number.isValid() && a.number.toDouble() != b.number.toDouble()) return a.number.toDouble() < b.number.toDouble();
            return collator.compare(a.path, b.path) < 0;
        });
    std::sort(out.begin(), out.end(), [&](const ComicSeries &a, const ComicSeries &b) { return collator.compare(a.title, b.title) < 0; });
    return out;
}
