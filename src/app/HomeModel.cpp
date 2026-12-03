#include "HomeModel.h"

#include "App.h"
#include "Async.h"
#include "Json.h"
#include "Metadata.h"
#include "Settings.h"

#include <QJSEngine>
#include <QPointer>
#include <QSet>
#include <QTimer>

HomeModel::HomeModel(QObject *parent) : QObject(parent) {}

HomeModel *HomeModel::create(QQmlEngine *, QJSEngine *)
{
    static HomeModel *model = new HomeModel(&App::instance());
    QJSEngine::setObjectOwnership(model, QJSEngine::CppOwnership);
    return model;
}

void HomeModel::reload()
{
    m_started = false;
    m_loaded = false;
    m_rows.clear();
    m_hero.clear();
    ++m_generation;
    Q_EMIT changed();
    ensureLoaded();
}

void HomeModel::ensureLoaded()
{
    if (m_started) return;
    m_started = true;
    const int generation = m_generation;
    Metadata *meta = &App::instance().meta();

    // The hero: the first trending titles with a backdrop, with their logo and genres.
    Async::launch([this, meta, generation]() -> QCoro::Task<void> {
        QList<MediaItem> trending;
        for (const MediaItem &m : co_await meta->trending())
            if (!m.backdropPath.isEmpty() && trending.size() < 6) trending.append(m);
        const QMap<int, QString> genres = co_await Async::orDefault(meta->genreNames());
        const QList<QString> logos = co_await Async::mapLimited<QString>(trending, 6, [meta](MediaItem item) {
            return Async::orDefault(meta->logo(item.type, item.id));
        });
        if (generation != m_generation) co_return;
        QVariantList hero;
        for (int i = 0; i < trending.size(); ++i) {
            QStringList names = trending[i].genres;
            if (names.isEmpty())
                for (int id : trending[i].genreIds)
                    if (genres.contains(id)) names.append(genres[id]);
            hero.append(QVariantMap{{"item", Json::toMap(trending[i])}, {"logoPath", logos[i]}, {"genres", QStringList(names.mid(0, 2))}});
        }
        m_hero = hero;
        Q_EMIT changed();
    });

    Async::launch([this, meta, generation]() -> QCoro::Task<void> {
        const QList<HomeRowSpec> specs = meta->homeRows();
        std::vector<QCoro::Task<QList<MediaItem>>> loads;
        for (const HomeRowSpec &spec : specs) loads.push_back(Async::orDefault(spec.load()));
        QVariantList rows;
        for (int i = 0; i < specs.size(); ++i) {
            const QList<MediaItem> items = co_await loads[i];
            QVariantList withPosters;
            for (const MediaItem &m : items)
                if (!m.posterPath.isEmpty()) withPosters.append(Json::toMap(m));
            if (!withPosters.isEmpty()) rows.append(QVariantMap{{"key", specs[i].key}, {"titleKey", specs[i].titleKey}, {"items", withPosters}});
        }
        if (generation != m_generation) co_return;
        m_rows = rows;
        m_loaded = true;
        Q_EMIT changed();
    });
}

namespace {
/** Trending titles for the empty search box: loaded once per run and metadata language. */
QPair<QString, QVariantList> &trendingCache()
{
    static QPair<QString, QVariantList> cache;
    return cache;
}

/** Stable while a quick result gets its TMDB id. */
QString keyOf(const MediaItem &m) { return Media::name(m.type) + ":" + (m.imdbId.isEmpty() ? QString::number(m.id) : m.imdbId); }
}

SearchModel::SearchModel(QObject *parent) : QObject(parent), m_debounce(new QTimer(this))
{
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(200);
    connect(m_debounce, &QTimer::timeout, this, &SearchModel::run);
    QTimer::singleShot(0, this, &SearchModel::run);
}

SearchModel::~SearchModel()
{
    if (m_cancelled) *m_cancelled = true;
}

void SearchModel::setQuery(const QString &query)
{
    if (query == m_query) return;
    m_query = query;
    Q_EMIT queryChanged();
    if (m_cancelled) *m_cancelled = true;
    if (query.trimmed().isEmpty()) run();
    else m_debounce->start();
}

void SearchModel::run()
{
    const QString q = m_query.trimmed();
    if (m_cancelled) *m_cancelled = true;
    m_cancelled = std::make_shared<bool>(false);
    auto cancelled = m_cancelled;
    QPointer<SearchModel> self(this);

    if (q.isEmpty()) {
        m_searching = false;
        const QString language = App::instance().settings()->current().language;
        if (trendingCache().first == language && !trendingCache().second.isEmpty()) {
            m_items = trendingCache().second;
            m_trending = true;
            m_resultsQuery.clear();
            Q_EMIT resultsChanged();
            return;
        }
        Async::launch([self, cancelled, language]() -> QCoro::Task<void> {
            const QList<MediaItem> list = co_await Async::orDefault(App::instance().meta().trending());
            const QVariantList items = Json::toList(list);
            if (!items.isEmpty()) trendingCache() = {language, items};
            if (!self || *cancelled) co_return;
            self->m_items = items;
            self->m_trending = true;
            self->m_resultsQuery.clear();
            Q_EMIT self->resultsChanged();
        });
        return;
    }

    m_searching = true;
    Q_EMIT resultsChanged();
    // Results show as they come in; what was on screen stays until the first answer for the new text.
    App::instance().meta().searchAsYouType(q, [self, q](const QList<MediaItem> &found) {
        if (!self) return;
        QVariantList items;
        QSet<QString> seen;
        for (const MediaItem &m : found) {
            if (m.posterPath.isEmpty() || seen.contains(keyOf(m))) continue;
            seen.insert(keyOf(m));
            QVariantMap map = Json::toMap(m);
            map.insert("key", keyOf(m));
            items.append(map);
        }
        self->m_items = items;
        self->m_trending = false;
        self->m_searching = false;
        self->m_resultsQuery = q;
        Q_EMIT self->resultsChanged();
    }, cancelled);
    // Nothing found at all: say so once the slow source has had its chance.
    QTimer::singleShot(8000, this, [this, cancelled, q] {
        if (*cancelled || !m_searching) return;
        m_searching = false;
        m_items.clear();
        m_trending = false;
        m_resultsQuery = q;
        Q_EMIT resultsChanged();
    });
}

void SearchModel::open(const QVariantMap &map)
{
    const MediaItem item = mediaItemFrom(map);
    if (item.id != 0) {
        Q_EMIT openItem(map);
        return;
    }
    QPointer<SearchModel> self(this);
    Async::launch([self, item]() -> QCoro::Task<void> {
        const auto resolved = co_await App::instance().meta().resolve(item);
        if (self && resolved) Q_EMIT self->openItem(Json::toMap(*resolved));
    });
}
