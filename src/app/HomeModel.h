#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

/** Home's rows and hero, loaded once and kept while other tabs are open (a QML singleton). */
class HomeModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    /** [{key, titleKey, items: [MediaItem]}] */
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    /** [{item, logoPath, genres}] */
    Q_PROPERTY(QVariantList hero READ hero NOTIFY changed)
    Q_PROPERTY(bool loaded READ loaded NOTIFY changed)
public:
    static HomeModel *create(QQmlEngine *, QJSEngine *);

    QVariantList rows() const { return m_rows; }
    QVariantList hero() const { return m_hero; }
    bool loaded() const { return m_loaded; }

    /** Loads once (later calls do nothing); reload() starts over (the metadata language changed). */
    Q_INVOKABLE void ensureLoaded();
    Q_INVOKABLE void reload();

Q_SIGNALS:
    void changed();

private:
    explicit HomeModel(QObject *parent = nullptr);

    QVariantList m_rows;
    QVariantList m_hero;
    bool m_loaded = false;
    bool m_started = false;
    int m_generation = 0;
};

/** Search: results as you type; trending titles while the box is empty. */
class SearchModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QVariantList items READ items NOTIFY resultsChanged)
    /** The list is the trending titles (empty box). */
    Q_PROPERTY(bool trending READ trending NOTIFY resultsChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY resultsChanged)
    /** The text the shown results are for. */
    Q_PROPERTY(QString resultsQuery READ resultsQuery NOTIFY resultsChanged)
public:
    explicit SearchModel(QObject *parent = nullptr);
    ~SearchModel() override;

    QString query() const { return m_query; }
    void setQuery(const QString &query);
    QVariantList items() const { return m_items; }
    bool trending() const { return m_trending; }
    bool searching() const { return m_searching; }
    QString resultsQuery() const { return m_resultsQuery; }

    /** Opens a result: a quick one may not have its TMDB id yet, so it is looked up first. */
    Q_INVOKABLE void open(const QVariantMap &item);

Q_SIGNALS:
    void queryChanged();
    void resultsChanged();
    /** A result is ready to open (with its TMDB id). */
    void openItem(const QVariantMap &item);

private:
    void run();

    QString m_query;
    QVariantList m_items;
    bool m_trending = false;
    bool m_searching = false;
    QString m_resultsQuery;
    std::shared_ptr<bool> m_cancelled;
    class QTimer *m_debounce;
};
