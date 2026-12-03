#pragma once

#include <QObject>
#include <QVariant>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include "ComicScan.h"

#include <optional>

class ReadingRepository;

/**
 * The comics and webtoons in the reader's folders. Scanned on a worker thread when the folders
 * change or the app opens, and kept in the cache so the library shows at once next time.
 */
class ComicLibrary : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    /** Every series, light: {key, title, cover, count, modified}, by title. */
    Q_PROPERTY(QVariantList series READ seriesQml NOTIFY changed)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
public:
    ComicLibrary(ReadingRepository *reading, QObject *parent = nullptr);

    const QList<ComicSeries> &all() const { return m_series; }
    std::optional<ComicSeries> find(const QString &key) const;
    QVariantList seriesQml() const;
    bool scanning() const { return m_scanning; }

    /** A series with its books, for its page: {key, title, folder, cover, books: [chapter…]}. */
    Q_INVOKABLE QVariantMap seriesOf(const QString &key) const;
    /** The reader's request for chapter [index] of a series (its chapters, which one, the series). */
    Q_INVOKABLE QVariantMap readRequest(const QString &seriesKey, int index) const;
    /** The reader's request to carry on with a "Continue reading" entry: its series' chapters if
     *  it's still in the library, else the chapter alone. */
    Q_INVOKABLE QVariantMap resumeRequest(const QVariantMap &progress) const;
    /** The reader's request for a comic file opened on its own (dropped on the window): its series
     *  if the library has it, else the file alone. */
    Q_INVOKABLE QVariantMap fileRequest(const QString &path) const;
    /** Looks at the folders again. */
    Q_INVOKABLE void rescan();

    /** A cover image URL for a book. */
    static QString coverUrl(const QString &path);

Q_SIGNALS:
    void changed();
    void scanningChanged();

private:
    QVariantMap chapterMap(const ComicSeries &series, const ComicBook &book) const;
    void loadCache();

    ReadingRepository *m_reading;
    QList<ComicSeries> m_series;
    QStringList m_folders;
    bool m_scanning = false;
    bool m_again = false;
};
