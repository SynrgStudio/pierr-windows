#include "ComicArchive.h"

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>

#include <archive.h>
#include <archive_entry.h>

#include <memory>

namespace {
const QStringList kComicSuffixes{"cbz", "zip", "cbr", "rar", "cb7", "7z", "cbt", "tar"};
const QStringList kImageSuffixes{"jpg", "jpeg", "png", "webp", "gif", "bmp"};

using Archive = std::unique_ptr<struct archive, decltype(&archive_read_free)>;

Archive open(const QString &path)
{
    Archive a(archive_read_new(), &archive_read_free);
    archive_read_support_format_all(a.get());
    archive_read_support_filter_all(a.get());
    if (archive_read_open_filename_w(a.get(), reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(path).utf16()), 1 << 16) != ARCHIVE_OK)
        return Archive(nullptr, &archive_read_free);
    return a;
}

QString errorOf(struct archive *a) { return QString::fromUtf8(archive_error_string(a) ? archive_error_string(a) : "unreadable"); }

QString entryName(struct archive_entry *entry)
{
    if (const char *utf8 = archive_entry_pathname_utf8(entry)) return QString::fromUtf8(utf8);
    if (const wchar_t *wide = archive_entry_pathname_w(entry)) return QString::fromWCharArray(wide);
    return QString::fromLocal8Bit(archive_entry_pathname(entry));
}

/** Not a page: hidden files and macOS's resource forks. */
bool ignored(const QString &name)
{
    const QString normal = QString(name).replace('\\', '/');
    if (normal.startsWith(QLatin1String("__MACOSX/")) || normal.contains(QLatin1String("/__MACOSX/"))) return true;
    return normal.section('/', -1).startsWith('.');
}

bool isComicInfo(const QString &name) { return QString(name).replace('\\', '/').section('/', -1).compare(QLatin1String("ComicInfo.xml"), Qt::CaseInsensitive) == 0; }

QByteArray readEntry(struct archive *a, struct archive_entry *entry)
{
    QByteArray data;
    const la_int64_t size = archive_entry_size_is_set(entry) ? archive_entry_size(entry) : 0;
    if (size > 0 && size < (1LL << 31)) data.reserve(qsizetype(size));
    char buffer[1 << 16];
    for (;;) {
        const la_ssize_t n = archive_read_data(a, buffer, sizeof buffer);
        if (n < 0) return {};
        if (n == 0) break;
        data.append(buffer, qsizetype(n));
    }
    return data;
}
}

bool ComicArchive::isComicFile(const QString &path) { return kComicSuffixes.contains(QFileInfo(path).suffix().toLower()); }

bool ComicArchive::isImage(const QString &name) { return kImageSuffixes.contains(QFileInfo(name).suffix().toLower()); }

void ComicArchive::naturalSort(QStringList &names)
{
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(names.begin(), names.end(), [&](const QString &a, const QString &b) { return collator.compare(a, b) < 0; });
}

QString ComicArchive::pageFileName(int index, const QString &name)
{
    return QStringLiteral("%1.%2").arg(index + 1, 4, 10, QChar('0')).arg(QFileInfo(name).suffix().toLower());
}

ComicArchive::Listing ComicArchive::list(const QString &path)
{
    Listing out;
    const QFileInfo info(path);
    if (info.isDir()) {
        const QDir dir(path);
        for (const QString &name : dir.entryList(QDir::Files | QDir::NoDotAndDotDot))
            if (isImage(name) && !ignored(name)) out.pages.append(name);
        naturalSort(out.pages);
        QFile comicInfo(dir.filePath(QStringLiteral("ComicInfo.xml")));
        if (comicInfo.open(QIODevice::ReadOnly)) out.comicInfo = comicInfo.readAll();
        return out;
    }
    Archive a = open(path);
    if (!a) {
        out.error = QStringLiteral("unreadable");
        return out;
    }
    struct archive_entry *entry = nullptr;
    int status;
    while ((status = archive_read_next_header(a.get(), &entry)) == ARCHIVE_OK || status == ARCHIVE_WARN) {
        const QString name = entryName(entry);
        if (archive_entry_filetype(entry) == AE_IFREG && !ignored(name)) {
            if (isImage(name)) out.pages.append(name);
            else if (isComicInfo(name) && out.comicInfo.isEmpty()) out.comicInfo = readEntry(a.get(), entry);
        }
        archive_read_data_skip(a.get());
    }
    if (status != ARCHIVE_EOF) out.error = errorOf(a.get());
    naturalSort(out.pages);
    return out;
}

QString ComicArchive::extract(const QString &path, const Listing &listing, const QString &dir, const std::function<bool(int)> &onPage)
{
    QHash<QString, int> order;
    for (int i = 0; i < listing.pages.size(); ++i) order.insert(listing.pages[i], i);
    Archive a = open(path);
    if (!a) return QStringLiteral("unreadable");
    QDir().mkpath(dir);
    struct archive_entry *entry = nullptr;
    int status;
    while ((status = archive_read_next_header(a.get(), &entry)) == ARCHIVE_OK || status == ARCHIVE_WARN) {
        const auto it = order.constFind(entryName(entry));
        if (it == order.constEnd() || archive_entry_filetype(entry) != AE_IFREG) {
            archive_read_data_skip(a.get());
            continue;
        }
        const QByteArray data = readEntry(a.get(), entry);
        if (data.isEmpty()) return errorOf(a.get());
        // Written whole, then renamed: the reader never sees half a page.
        QSaveFile file(dir + "/" + pageFileName(*it, it.key()));
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) return file.errorString();
        if (onPage && !onPage(*it)) return {};
    }
    return status == ARCHIVE_EOF ? QString() : errorOf(a.get());
}

QByteArray ComicArchive::firstPage(const QString &path)
{
    const Listing listing = list(path);
    if (listing.pages.isEmpty()) return {};
    if (QFileInfo(path).isDir()) {
        QFile file(QDir(path).filePath(listing.pages[0]));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    Archive a = open(path);
    if (!a) return {};
    struct archive_entry *entry = nullptr;
    while (archive_read_next_header(a.get(), &entry) == ARCHIVE_OK) {
        if (entryName(entry) == listing.pages[0]) return readEntry(a.get(), entry);
        archive_read_data_skip(a.get());
    }
    return {};
}
