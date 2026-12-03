#pragma once

#include <QAbstractListModel>
#include <QPointer>
#include <QSize>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <functional>
#include <memory>

/**
 * The reader: a chapter's pages, as they become readable files, and where the reader is in them.
 *
 * open() takes a request: {series: {key, title, cover}, chapters: [{key, title, cover, source}…],
 * index}. A chapter's source is where its pages come from: {kind: "file", path} for a comic file or
 * a folder of images. Archives are extracted to the cache in the background, page by page, so the
 * first page shows before the last one is out.
 */
class ReaderModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantMap series READ series NOTIFY chapterChanged)
    Q_PROPERTY(QVariantMap chapter READ chapter NOTIFY chapterChanged)
    Q_PROPERTY(int chapterIndex READ chapterIndex NOTIFY chapterChanged)
    Q_PROPERTY(int chapterCount READ chapterCount NOTIFY chapterChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int readyCount READ readyCount NOTIFY progressChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY progressChanged)
    /** A book being downloaded from a server first: 0 to 1; -1 when not. */
    Q_PROPERTY(double downloadFraction READ downloadFraction NOTIFY progressChanged)
    Q_PROPERTY(QString error READ error NOTIFY progressChanged)
    /** "vertical", "ltr", "rtl" or "double"; "" until there are pages enough to tell. */
    Q_PROPERTY(QString mode READ mode NOTIFY modeChanged)
    /** The choice for the series: "auto", or one of the modes. */
    Q_PROPERTY(QString modeChoice READ modeChoice NOTIFY modeChanged)
    /** Where to start: the saved page and how far into it. */
    Q_PROPERTY(int startPage READ startPage NOTIFY chapterChanged)
    Q_PROPERTY(double startOffset READ startOffset NOTIFY chapterChanged)
    Q_PROPERTY(int page READ page NOTIFY pageChanged)
    /** Two-page mode's spreads: [[0], [1, 2], [3], …] (a cover and wide pages stand alone). */
    Q_PROPERTY(QVariantList spreads READ spreads NOTIFY spreadsChanged)
public:
    enum Role { FileRole = Qt::UserRole + 1, WidthRole, HeightRole, ReadyRole };

    explicit ReaderModel(QObject *parent = nullptr);
    ~ReaderModel() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QVariantMap series() const { return m_series; }
    QVariantMap chapter() const { return m_chapters.value(m_index).toMap(); }
    int chapterIndex() const { return m_index; }
    int chapterCount() const { return int(m_chapters.size()); }
    int readyCount() const { return m_ready; }
    bool loading() const { return m_loading; }
    double downloadFraction() const { return m_download; }
    QString error() const { return m_error; }
    QString mode() const { return m_mode; }
    QString modeChoice() const;
    int startPage() const { return m_startPage; }
    double startOffset() const { return m_startOffset; }
    int page() const { return m_page; }
    QVariantList spreads() const { return m_spreads; }

    Q_INVOKABLE void open(const QVariantMap &request);
    Q_INVOKABLE void openChapter(int index);
    /** The reader moved: the page on screen, how far into it, and whether it reached the end. */
    Q_INVOKABLE void setPosition(int page, double offset, bool atEnd);
    Q_INVOKABLE void setMode(const QString &choice);
    /** Saves where the reader is (closing). */
    Q_INVOKABLE void finish();

    struct Page
    {
        QString file;
        QSize size;
    };

    /** Where a load's results go: to this model, on the GUI thread, while its chapter is open. */
    struct Sink
    {
        QPointer<ReaderModel> self;
        std::shared_ptr<std::atomic<bool>> stop;
        void post(std::function<void(ReaderModel *)> fn) const;
        void counted(int n, QByteArray comicInfo) const;
        void landed(int i, QString file, QSize size) const;
        void failed(QString error) const;
    };

Q_SIGNALS:
    void chapterChanged();
    void countChanged();
    void progressChanged();
    void modeChanged();
    void pageChanged();
    void spreadsChanged();

private:
    void load();
    void loadStream(const QVariantMap &source, const Sink &sink);
    void loadDownload(const QVariantMap &source, const Sink &sink);
    void pageLanded(int index, const QString &file, QSize size);
    void decideMode();
    void computeSpreads();
    void save();

    QVariantMap m_series;
    QVariantList m_chapters;
    int m_index = -1;
    QVector<Page> m_pages;
    int m_ready = 0;
    bool m_loading = false;
    double m_download = -1;
    QString m_error;
    QString m_mode;
    QString m_hint;
    int m_startPage = 0;
    double m_startOffset = 0;
    int m_page = 0;
    double m_offset = 0;
    bool m_read = false;
    QVariantList m_spreads;
    QTimer m_saveTimer;
    /** The running load's stop flag: a new chapter stops the last one's extraction. */
    std::shared_ptr<std::atomic<bool>> m_stop;
};
