#include "OpdsModel.h"

#include "App.h"
#include "Async.h"
#include "ComicImages.h"
#include "ComicScan.h"
#include "Reading.h"
#include "Remote.h"
#include "Suwayomi.h"

#include <QDateTime>
#include <QPointer>
#include <QRegularExpression>
#include <QUrlQuery>

OpdsModel::OpdsModel(QObject *parent) : QObject(parent) {}

QVariantList OpdsModel::entries() const
{
    QVariantList out;
    for (const Opds::Entry &e : m_feed.entries) {
        QVariantMap map = e.toMap();
        // A book without a picture takes the feed's (a series' cover over its chapters).
        const QUrl cover = e.cover.isEmpty() && e.isBook() ? m_feed.cover : e.cover;
        map.insert("cover", ComicImages::remoteUrl(m_serverId, cover.toString()));
        map.insert("hasCover", !cover.isEmpty());
        out.append(map);
    }
    return out;
}

bool OpdsModel::isSeries() const
{
    if (m_url.scheme() == QLatin1String("suwayomi-search") || m_feed.title.isEmpty()) return false;
    return std::any_of(m_feed.entries.begin(), m_feed.entries.end(), [](const Opds::Entry &e) { return e.isBook(); });
}

bool OpdsModel::followed() const { return App::instance().reading()->isFollowed(seriesKey()); }

void OpdsModel::toggleFollow()
{
    ReadingRepository *reading = App::instance().reading();
    if (reading->isFollowed(seriesKey())) {
        reading->unfollow(seriesKey());
    } else {
        FollowedSeries f;
        f.key = seriesKey();
        f.serverId = m_serverId;
        f.url = m_url.toString();
        f.title = m_feed.title;
        QUrl cover = m_feed.cover;
        for (const Opds::Entry &e : m_feed.entries)
            if (cover.isEmpty() && !e.cover.isEmpty()) cover = e.cover;
        f.cover = cover.toString();
        reading->follow(f);
        // What is there now is the starting point: only later chapters are new.
        App::instance().checkChaptersSoon();
    }
    Q_EMIT changed();
}

void OpdsModel::open(const QString &serverId, const QString &url)
{
    m_serverId = serverId;
    const auto server = App::instance().reading()->server(serverId);
    if (!server) {
        m_error = QStringLiteral("unknown server");
        Q_EMIT changed();
        return;
    }
    // A Suwayomi server's catalog is its OPDS feed; it opens on "Explore", the sources of its
    // extensions (its own library is what was added in Suwayomi, often nothing).
    m_suwayomi = server->kind == QLatin1String("suwayomi");
    const QString root = m_suwayomi ? server->url + "/api/opds/v1.2/explore" : server->url;
    m_url = QUrl(url.isEmpty() ? root : url);
    App::instance().reading()->markSeen(seriesKey());
    load(m_url, false);
}

QString OpdsModel::sourceId() const
{
    // A Suwayomi source's page: its search goes through GraphQL (its OPDS search is the library's).
    static const QRegularExpression source(QStringLiteral("/explore/source/(-?\\d+)"));
    const auto m = source.match(m_url.path());
    return m_suwayomi && m.hasMatch() ? m.captured(1) : QString();
}

bool OpdsModel::canSearch() const
{
    return !sourceId().isEmpty() || !m_feed.searchTemplate.isEmpty() || !m_feed.searchDescription.isEmpty();
}

void OpdsModel::reload() { load(m_url, false); }

void OpdsModel::loadMore()
{
    if (canLoadMore()) load(m_feed.next, true);
}

void OpdsModel::load(const QUrl &url, bool append)
{
    m_loading = true;
    m_error.clear();
    m_errorDetail.clear();
    m_loadingSince = QDateTime::currentMSecsSinceEpoch();
    Q_EMIT changed();
    const int generation = ++m_generation;
    const Headers auth = App::instance().reading()->authHeaders(m_serverId);
    QPointer<OpdsModel> self(this);
    const QString serverId = m_serverId;
    // A page of a Suwayomi source (or a search in one) is that source's site answering.
    const bool fromSource = m_suwayomi && (url.scheme() == QLatin1String("suwayomi-search") || url.path().contains(QLatin1String("/explore/source/")));
    Async::launch([self, url, auth, append, generation, serverId, fromSource]() -> QCoro::Task<void> {
        Opds::Feed feed;
        QString error, detail;
        co_await Suwayomi::wake(serverId);
        try {
            // "suwayomi-search:/<source>/<page>?q=…": a search in one of a Suwayomi's sources.
            if (url.scheme() == QLatin1String("suwayomi-search")) {
                const QStringList parts = url.path().split('/', Qt::SkipEmptyParts);
                feed = co_await Suwayomi::searchSource(serverId, parts.value(0), QUrlQuery(url).queryItemValue("q", QUrl::FullyDecoded), parts.value(1).toInt());
            } else {
                feed = Opds::parse(co_await Remote::get(url, auth, 60'000), url);
            }
            if (!feed.error.isEmpty()) {
                error = fromSource ? QStringLiteral("source") : QStringLiteral("server");
                detail = feed.error;
            }
        } catch (const HttpError &e) {
            // In words a person can act on; the technical text goes underneath.
            detail = e.text;
            if (e.code == 401 || e.code == 403) error = QStringLiteral("auth");
            else if (e.code >= 400) error = fromSource ? QStringLiteral("source") : QStringLiteral("server");
            else if (e.text.contains(QLatin1String("cancel"), Qt::CaseInsensitive) || e.text.contains(QLatin1String("timed out"), Qt::CaseInsensitive))
                error = QStringLiteral("timeout");
            else error = QStringLiteral("offline");
        }
        if (!self || self->m_generation != generation) co_return;
        self->m_loading = false;
        if (!error.isEmpty()) {
            self->m_error = error;
            self->m_errorDetail = detail;
        } else if (append) {
            self->m_feed.entries.append(feed.entries);
            self->m_feed.next = feed.next;
        } else {
            self->m_feed = feed;
        }
        Q_EMIT self->changed();
    });
}

void OpdsModel::search(const QString &text)
{
    if (text.trimmed().isEmpty() || !canSearch()) return;
    const QString terms = QString::fromLatin1(QUrl::toPercentEncoding(text.trimmed()));
    if (!sourceId().isEmpty()) {
        Q_EMIT searchReady(QStringLiteral("suwayomi-search:/%1/1?q=%2").arg(sourceId(), terms), text);
        return;
    }
    if (!m_feed.searchTemplate.isEmpty()) {
        Q_EMIT searchReady(QString(m_feed.searchTemplate).replace(QLatin1String("{searchTerms}"), terms), text);
        return;
    }
    // An OpenSearch description first: it has the template.
    const QUrl description = m_feed.searchDescription;
    const Headers auth = App::instance().reading()->authHeaders(m_serverId);
    QPointer<OpdsModel> self(this);
    Async::launch([self, description, auth, terms, text]() -> QCoro::Task<void> {
        QString tmpl;
        try {
            tmpl = Opds::searchTemplateIn(co_await Remote::get(description, auth, 30'000), description);
        } catch (const HttpError &) {
        }
        if (!self || tmpl.isEmpty()) co_return;
        self->m_feed.searchTemplate = tmpl;
        Q_EMIT self->searchReady(QString(tmpl).replace(QLatin1String("{searchTerms}"), terms), text);
    });
}

QVariantMap OpdsModel::chapterFor(const Opds::Entry &e) const
{
    QVariantMap source{{"server", m_serverId}};
    if (!e.stream.isEmpty() && e.pages > 0) {
        source.insert("kind", "pse");
        source.insert("stream", e.stream);
        source.insert("pages", e.pages);
    } else if (e.acquisitions.isEmpty() && !e.detail.isEmpty()) {
        source.insert("kind", "opdsEntry");
        source.insert("url", e.detail.toString());
    } else {
        source.insert("kind", "download");
        source.insert("href", e.acquisitions.value(0).first.toString());
        source.insert("ext", Opds::extensionFor(e.acquisitions.value(0).second, e.acquisitions.value(0).first));
    }
    const QString id = !e.id.isEmpty() ? e.id : !e.stream.isEmpty() ? e.stream : !e.detail.isEmpty() ? e.detail.toString() : e.acquisitions.value(0).first.toString();
    return {{"key", "opds:" + m_serverId + ":" + id}, {"title", e.title},
            {"cover", ComicImages::remoteUrl(m_serverId, (e.cover.isEmpty() ? m_feed.cover : e.cover).toString())}, {"source", source}};
}

QVariantList OpdsModel::chapters() const
{
    QVariantList out;
    for (const Opds::Entry &e : m_feed.entries)
        if (e.isBook()) out.append(chapterFor(e));
    return out;
}

QVariantMap OpdsModel::readRequest(int index) const
{
    QVariantList chapters;
    int at = 0;
    for (int i = 0; i < m_feed.entries.size(); ++i) {
        const Opds::Entry &e = m_feed.entries[i];
        if (!e.isBook()) continue;
        if (i == index) at = int(chapters.size());
        chapters.append(chapterFor(e));
    }
    if (chapters.isEmpty()) return {};
    // Newest first (Suwayomi's order): the reader goes oldest to newest, so "next" is the next one.
    const QVariant first = ComicScan::numberIn(chapters.first().toMap().value("title").toString());
    const QVariant last = ComicScan::numberIn(chapters.last().toMap().value("title").toString());
    if (chapters.size() > 1 && first.isValid() && last.isValid() && first.toDouble() > last.toDouble()) {
        std::reverse(chapters.begin(), chapters.end());
        at = int(chapters.size()) - 1 - at;
    }
    const QString cover = chapters.value(0).toMap().value("cover").toString();
    return {{"series", QVariantMap{{"key", "opds:" + m_serverId + ":" + m_url.toString()}, {"title", m_feed.title}, {"cover", cover}}},
            {"chapters", chapters}, {"index", at}};
}
