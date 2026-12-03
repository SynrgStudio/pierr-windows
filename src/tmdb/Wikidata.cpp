#include "Wikidata.h"

#include "Http.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QUrlQuery>

#include <algorithm>

namespace {
/** A shared universe with dozens of films is not a saga anyone scrolls through. */
constexpr int kMaxParts = 40;

bool isImdb(const QString &id)
{
    static const QRegularExpression imdb(QStringLiteral(R"(^tt\d{5,10}$)"));
    return imdb.match(id).hasMatch();
}

/** The name in the language, else in English, else the "mul" label (the same in every language). */
template<class Rows>
QString label(const Rows &rows)
{
    for (const char *key : {"label", "labelEn", "labelMul"})
        for (const auto &row : rows)
            if (!row.value(key).isEmpty()) return row.value(key);
    return {};
}
}

QCoro::Task<std::optional<QList<Wikidata::Row>>> Wikidata::run(QString query)
{
    QUrl url(QStringLiteral("https://query.wikidata.org/sparql"));
    QUrlQuery q;
    q.addQueryItem("query", QString::fromLatin1(QUrl::toPercentEncoding(query)));
    url.setQuery(q);
    QJsonDocument doc;
    try {
        // Wikidata asks every client to say what it is.
        doc = co_await Http::instance().getJson(url, {{"Accept", "application/sparql-results+json"},
            {"User-Agent", Http::userAgent() + " (https://github.com/SynrgStudio/pierr-android)"}});
    } catch (...) {
        co_return std::nullopt;
    }
    QList<Row> rows;
    for (const QJsonValue &binding : doc.object()["results"].toObject()["bindings"].toArray()) {
        Row row;
        const QJsonObject o = binding.toObject();
        for (auto it = o.begin(); it != o.end(); ++it) row.insert(it.key(), it.value().toObject()["value"].toString());
        rows.append(row);
    }
    co_return rows;
}

QCoro::Task<std::optional<Wikidata::SagaRef>> Wikidata::saga(QString imdbId, QString language)
{
    if (!isImdb(imdbId)) co_return std::nullopt;
    const QString query = QStringLiteral(R"(SELECT ?series ?label ?labelEn ?labelMul ?tmdb ?date ?ord WHERE {
  ?film wdt:P345 "%1"; wdt:P179 ?series.
  ?item wdt:P179 ?series; wdt:P4947 ?tmdb.
  OPTIONAL { ?item p:P179 ?st. ?st ps:P179 ?series; pq:P1545 ?ord. }
  OPTIONAL { ?item wdt:P577 ?date. }
  OPTIONAL { ?series rdfs:label ?label. FILTER(LANG(?label) = "%2") }
  OPTIONAL { ?series rdfs:label ?labelEn. FILTER(LANG(?labelEn) = "en") }
  OPTIONAL { ?series rdfs:label ?labelMul. FILTER(LANG(?labelMul) = "mul") }
})").arg(imdbId, language);
    const auto rows = co_await run(query);
    if (!rows) co_return std::nullopt;

    QMap<QString, QList<Row>> bySeries;
    for (const Row &row : *rows)
        if (!row.value("series").isEmpty()) bySeries[row.value("series")].append(row);
    QString chosen;
    int chosenSize = INT_MAX;
    for (auto it = bySeries.begin(); it != bySeries.end(); ++it) {
        QSet<int> ids;
        for (const Row &row : it.value()) {
            bool ok = false;
            const int id = row.value("tmdb").toInt(&ok);
            if (ok) ids.insert(id);
        }
        if (ids.size() >= 2 && ids.size() <= kMaxParts && ids.size() < chosenSize) {
            chosen = it.key();
            chosenSize = int(ids.size());
        }
    }
    if (chosen.isEmpty()) co_return std::nullopt;
    const QList<Row> &list = bySeries[chosen];
    const QString name = label(list);
    if (name.isEmpty()) co_return std::nullopt;

    struct Part { int tmdb; QString date; std::optional<int> ord; };
    QList<Part> parts;
    for (const Row &row : list) {
        bool ok = false;
        const int tmdb = row.value("tmdb").toInt(&ok);
        if (!ok) continue;
        const QString date = row.value("date").left(10);
        bool ordOk = false;
        const int ord = row.value("ord").toInt(&ordOk);
        auto it = std::find_if(parts.begin(), parts.end(), [&](const Part &p) { return p.tmdb == tmdb; });
        if (it == parts.end()) {
            parts.append({tmdb, date, ordOk ? std::optional<int>(ord) : std::nullopt});
            continue;
        }
        // Several release dates (one per country): the first one counts.
        if (!date.isEmpty() && (it->date.isEmpty() || date < it->date)) it->date = date;
        if (ordOk && (!it->ord || ord < *it->ord)) it->ord = ord;
    }
    std::stable_sort(parts.begin(), parts.end(), [](const Part &a, const Part &b) {
        if (a.date.isEmpty() != b.date.isEmpty()) return !a.date.isEmpty();
        if (a.date != b.date) return a.date < b.date;
        if (a.ord.has_value() != b.ord.has_value()) return a.ord.has_value();
        return a.ord.value_or(0) < b.ord.value_or(0);
    });
    SagaRef ref{name, {}};
    for (const Part &p : parts) ref.tmdbIds.append(p.tmdb);
    co_return ref;
}

QCoro::Task<std::optional<QList<Wikidata::Work>>> Wikidata::filmography(QString titleImdb, QString name, QString language)
{
    if (!isImdb(titleImdb)) co_return std::nullopt;
    QString quoted = name;
    quoted.replace("\\", "\\\\").replace("\"", "\\\"");
    const QString query = QStringLiteral(R"(SELECT ?work ?movie ?tv ?date ?links ?label ?labelEn ?labelMul WHERE {
  ?title wdt:P345 "%1"; wdt:P161 ?person.
  FILTER EXISTS { ?person rdfs:label ?name. FILTER(STR(?name) = "%2") }
  ?work wdt:P161 ?person; wikibase:sitelinks ?links.
  OPTIONAL { ?work wdt:P4947 ?movie. }
  OPTIONAL { ?work wdt:P4983 ?tv. }
  FILTER(BOUND(?movie) || BOUND(?tv))
  OPTIONAL { ?work wdt:P577 ?date. }
  OPTIONAL { ?work rdfs:label ?label. FILTER(LANG(?label) = "%3") }
  OPTIONAL { ?work rdfs:label ?labelEn. FILTER(LANG(?labelEn) = "en") }
  OPTIONAL { ?work rdfs:label ?labelMul. FILTER(LANG(?labelMul) = "mul") }
})").arg(titleImdb, quoted, language);
    const auto rows = co_await run(query);
    if (!rows) co_return std::nullopt;
    QMap<QString, QList<Row>> byWork;
    QStringList order;
    for (const Row &row : *rows) {
        const QString work = row.value("work");
        if (work.isEmpty()) continue;
        if (!byWork.contains(work)) order.append(work);
        byWork[work].append(row);
    }
    QList<Work> out;
    QSet<QString> seen;
    for (const QString &work : order) {
        const QList<Row> &list = byWork[work];
        const Row &first = list.first();
        bool movieOk = false, tvOk = false;
        const int movie = first.value("movie").toInt(&movieOk);
        const int tv = first.value("tv").toInt(&tvOk);
        if (!movieOk && !tvOk) continue;
        QString year;
        for (const Row &row : list) {
            const QString y = row.value("date").left(4);
            if (!y.isEmpty() && (year.isEmpty() || y < year)) year = y;
        }
        Work w{movieOk ? Media::Type::Movie : Media::Type::Tv, movieOk ? movie : tv, label(list), year, first.value("links").toInt()};
        const QString key = Media::name(w.type) + ":" + QString::number(w.tmdbId);
        if (seen.contains(key)) continue;
        seen.insert(key);
        out.append(w);
    }
    co_return out;
}
