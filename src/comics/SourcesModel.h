#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

/**
 * A Suwayomi server's sources (its installed extensions), and a search across all of them at once:
 * each source answers on its own, and its results show as they come.
 */
class SourcesModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    /** {id, server, name, lang, icon, catalog} (catalog: the source's OPDS feed). */
    Q_PROPERTY(QVariantList sources READ sources NOTIFY changed)
    /** Per source searched: {id, name, icon, loading, error, series: [{title, cover, navigation}]};
     *  the ones with results first. */
    Q_PROPERTY(QVariantList results READ results NOTIFY changed)
    Q_PROPERTY(QString query READ query NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit SourcesModel(QObject *parent = nullptr);

    QVariantList sources() const { return m_sources; }
    QVariantList results() const;
    QString query() const { return m_query; }
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }

    /** The sources of one Suwayomi server, or of all of them ("" ). */
    Q_INVOKABLE void load(const QString &serverId);
    Q_INVOKABLE void search(const QString &text);
    Q_INVOKABLE void clearSearch();

Q_SIGNALS:
    void changed();

private:
    QString m_serverId;
    QVariantList m_sources;
    QList<QVariantMap> m_results;
    QString m_query;
    bool m_loading = false;
    QString m_error;
    int m_generation = 0;
    int m_loadGeneration = 0;
};
