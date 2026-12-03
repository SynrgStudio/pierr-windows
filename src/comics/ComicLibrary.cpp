#include "ComicLibrary.h"

#include "ComicImages.h"
#include "Json.h"
#include "Paths.h"
#include "Reading.h"
#include "Registry.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QtConcurrentRun>

PIERR_REGISTER(Json::registerGadget<ComicBook>(); Json::registerGadget<ComicSeries>());

namespace {
QString cacheFile() { return Paths::ensure(Paths::cache() + "/comics") + "/library.json"; }
}

ComicLibrary::ComicLibrary(ReadingRepository *reading, QObject *parent) : QObject(parent), m_reading(reading)
{
    loadCache();
    m_folders = reading->folders();
    connect(reading, &ReadingRepository::changed, this, [this] {
        const QStringList folders = m_reading->folders();
        if (folders == m_folders) return;
        m_folders = folders;
        rescan();
    });
}

void ComicLibrary::loadCache()
{
    QFile file(cacheFile());
    if (!file.open(QIODevice::ReadOnly)) return;
    m_series = Json::fromArray<ComicSeries>(QJsonDocument::fromJson(file.readAll()).array());
}

QString ComicLibrary::coverUrl(const QString &path) { return QStringLiteral("image://comiccover/") + ComicImages::idFor(path); }

void ComicLibrary::rescan()
{
    if (m_scanning) {
        m_again = true;
        return;
    }
    m_scanning = true;
    Q_EMIT scanningChanged();
    const QStringList folders = m_reading->folders();
    QtConcurrent::run([folders] { return ComicScan::scan(folders); }).then(this, [this](const QList<ComicSeries> &series) {
        m_scanning = false;
        if (series != m_series) {
            m_series = series;
            QSaveFile file(cacheFile());
            if (file.open(QIODevice::WriteOnly)) {
                file.write(QJsonDocument(Json::toArray(m_series)).toJson(QJsonDocument::Compact));
                file.commit();
            }
            Q_EMIT changed();
        }
        Q_EMIT scanningChanged();
        if (std::exchange(m_again, false)) rescan();
    });
}

std::optional<ComicSeries> ComicLibrary::find(const QString &key) const
{
    for (const ComicSeries &s : m_series)
        if (s.key == key) return s;
    return std::nullopt;
}

QVariantList ComicLibrary::seriesQml() const
{
    QVariantList out;
    for (const ComicSeries &s : m_series)
        out.append(QVariantMap{{"key", s.key}, {"title", s.title}, {"count", int(s.books.size())},
                               {"cover", s.books.isEmpty() ? QString() : coverUrl(s.books.first().path)}, {"modified", double(s.modified)}});
    return out;
}

QVariantMap ComicLibrary::chapterMap(const ComicSeries &series, const ComicBook &book) const
{
    return {{"key", book.key}, {"title", book.title}, {"number", book.number}, {"series", series.key}, {"seriesTitle", series.title},
            {"cover", coverUrl(book.path)}, {"source", QVariantMap{{"kind", "file"}, {"path", book.path}}}};
}

QVariantMap ComicLibrary::seriesOf(const QString &key) const
{
    const auto s = find(key);
    if (!s) return {};
    QVariantList books;
    for (const ComicBook &b : s->books) books.append(chapterMap(*s, b));
    return {{"key", s->key}, {"title", s->title}, {"folder", s->folder},
            {"cover", s->books.isEmpty() ? QString() : coverUrl(s->books.first().path)}, {"books", books}};
}

QVariantMap ComicLibrary::readRequest(const QString &seriesKey, int index) const
{
    const QVariantMap s = seriesOf(seriesKey);
    if (s.isEmpty()) return {};
    return {{"series", QVariantMap{{"key", s.value("key")}, {"title", s.value("title")}, {"cover", s.value("cover")}}},
            {"chapters", s.value("books")}, {"index", index}};
}

QVariantMap ComicLibrary::fileRequest(const QString &path) const
{
    const QString key = "file:" + path;
    for (const ComicSeries &s : m_series)
        for (int i = 0; i < s.books.size(); ++i)
            if (s.books[i].key == key || QFileInfo(s.books[i].path) == QFileInfo(path)) return readRequest(s.key, i);
    const QString title = QFileInfo(path).completeBaseName();
    const QVariantMap chapter{{"key", key}, {"title", title}, {"cover", coverUrl(path)}, {"series", key}, {"seriesTitle", title},
                              {"source", QVariantMap{{"kind", "file"}, {"path", path}}}};
    return {{"series", QVariantMap{{"key", key}, {"title", title}, {"cover", coverUrl(path)}}}, {"chapters", QVariantList{chapter}}, {"index", 0}};
}

QVariantMap ComicLibrary::resumeRequest(const QVariantMap &progress) const
{
    const QString seriesKey = progress.value("series").toString();
    const QString key = progress.value("key").toString();
    const QVariantMap s = seriesOf(seriesKey);
    const QVariantList books = s.value("books").toList();
    for (int i = 0; i < books.size(); ++i)
        if (books[i].toMap().value("key").toString() == key) return readRequest(seriesKey, i);
    const QVariantMap chapter{{"key", key}, {"title", progress.value("title")}, {"cover", progress.value("cover")}, {"source", progress.value("source")}};
    return {{"series", QVariantMap{{"key", seriesKey}, {"title", progress.value("seriesTitle")}, {"cover", progress.value("cover")}}},
            {"chapters", QVariantList{chapter}}, {"index", 0}};
}
