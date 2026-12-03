#pragma once

#include "Opds.h"

#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

/**
 * One page of an OPDS catalog, for its screen: folders to go into and books to read. More pages
 * load as the list ends; a search replaces the page with its results.
 */
class OpdsModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString serverId READ serverId NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    /** {id, title, author, summary, navigation, cover, book, readable, pages, …} (Opds::Entry), with
     *  the cover as a picture URL QML can show. */
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    /** "auth", "source" (a Suwayomi source's site failed), "server", "timeout" or "offline"; "" when fine. */
    Q_PROPERTY(QString error READ error NOTIFY changed)
    /** What the error said, for underneath the explanation. */
    Q_PROPERTY(QString errorDetail READ errorDetail NOTIFY changed)
    /** When the current load started (ms since the epoch), for "still loading, N s". */
    Q_PROPERTY(double loadingSince READ loadingSince NOTIFY changed)
    Q_PROPERTY(bool fromSource READ fromSource NOTIFY changed)
    Q_PROPERTY(bool canLoadMore READ canLoadMore NOTIFY changed)
    Q_PROPERTY(bool canSearch READ canSearch NOTIFY changed)
    /** A series: a feed of chapters (not a search) that can be followed. */
    Q_PROPERTY(bool isSeries READ isSeries NOTIFY changed)
    Q_PROPERTY(bool followed READ followed NOTIFY changed)
    /** The series' key in the reader (its progress and AniList entry go under it). */
    Q_PROPERTY(QString seriesKey READ seriesKey NOTIFY changed)
public:
    explicit OpdsModel(QObject *parent = nullptr);

    QString serverId() const { return m_serverId; }
    QString title() const { return m_feed.title; }
    QVariantList entries() const;
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    QString errorDetail() const { return m_errorDetail; }
    double loadingSince() const { return double(m_loadingSince); }
    bool fromSource() const { return !sourceId().isEmpty() || m_url.scheme() == QLatin1String("suwayomi-search"); }
    bool canLoadMore() const { return !m_feed.next.isEmpty() && !m_loading; }
    bool canSearch() const;
    bool isSeries() const;
    bool followed() const;
    /** Follows this series (its new chapters are announced), or stops. */
    Q_INVOKABLE void toggleFollow();
    /** The feed's chapters as the reader has them ({key, title, …}). */
    Q_INVOKABLE QVariantList chapters() const;

    /** Opens a feed of a server ([url] empty: its root). */
    Q_INVOKABLE void open(const QString &serverId, const QString &url = {});
    Q_INVOKABLE void loadMore();
    Q_INVOKABLE void reload();
    /** The search results, as a feed of their own: its URL, for a new screen. */
    Q_INVOKABLE void search(const QString &text);
    /** The reader's request for the book at [index]: the feed's readable books are its chapters. */
    Q_INVOKABLE QVariantMap readRequest(int index) const;

Q_SIGNALS:
    void changed();
    /** A search's results are at [url] (the screen opens them). */
    void searchReady(const QString &url, const QString &text);

private:
    void load(const QUrl &url, bool append);
    QVariantMap chapterFor(const Opds::Entry &entry) const;
    /** The Suwayomi source this page is of, or "". */
    QString sourceId() const;
    QString seriesKey() const { return "opds:" + m_serverId + ":" + m_url.toString(); }

    QString m_serverId;
    bool m_suwayomi = false;
    QUrl m_url;
    Opds::Feed m_feed;
    bool m_loading = false;
    QString m_error;
    QString m_errorDetail;
    qint64 m_loadingSince = 0;
    int m_generation = 0;
};
