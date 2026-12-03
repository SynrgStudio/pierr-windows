#include "PersonModel.h"

#include "App.h"
#include "Async.h"
#include "Http.h"
#include "Json.h"
#include "Metadata.h"
#include "Strings.h"

#include <QDate>
#include <QJsonObject>
#include <QLocale>
#include <QPointer>

PersonModel::PersonModel(QObject *parent) : QObject(parent) {}

void PersonModel::load()
{
    m_person.name = m_name;
    m_person.profilePath = m_photo.isEmpty() ? QString() : m_photo;
    m_loading = true;
    m_error.clear();
    Q_EMIT changed();
    QPointer<PersonModel> self(this);
    Metadata &meta = App::instance().meta();
    if (m_personId >= 0 && meta.hasKey()) {
        const int id = m_personId;
        Async::launch([self, id, &meta]() -> QCoro::Task<void> {
            try {
                Person p = co_await meta.person(id);
                if (!self) co_return;
                if (p.profilePath.isEmpty()) p.profilePath = self->m_photo;
                self->m_person = p;
                self->m_knownFor = p.knownFor;
                self->m_credits = p.credits;
            } catch (const HttpError &e) {
                if (!self) co_return;
                self->m_error = e.text.isEmpty() ? Strings::get("detail_no_connection") : e.text;
            }
            self->m_loading = false;
            Q_EMIT self->changed();
        });
        return;
    }
    const QString name = m_name, titleImdb = m_titleImdb;
    Async::launch([self, name, titleImdb, &meta]() -> QCoro::Task<void> {
        auto works = titleImdb.isEmpty() ? QCoro::Task<std::optional<QList<Wikidata::Work>>>([]() -> QCoro::Task<std::optional<QList<Wikidata::Work>>> { co_return std::nullopt; }())
                                         : meta.filmography(titleImdb, name);
        const QList<MediaItem> quick = co_await Async::orDefault(meta.personCredits(name));
        if (!self) co_return;
        self->m_credits = newestFirst(quick);
        Q_EMIT self->changed();
        const auto wiki = co_await works;
        if (!self) co_return;
        QList<MediaItem> all = quick;
        auto keyOf = [](Media::Type t, int id) { return Media::name(t) + ":" + QString::number(id); };
        QSet<QString> keys;
        for (const MediaItem &m : quick) keys.insert(keyOf(m.type, m.id));
        if (wiki)
            for (const Wikidata::Work &w : *wiki) {
                if (keys.contains(keyOf(w.type, w.tmdbId))) continue;
                keys.insert(keyOf(w.type, w.tmdbId));
                MediaItem m;
                m.id = w.tmdbId;
                m.type = w.type;
                m.title = w.title;
                if (!w.year.isEmpty()) m.year = w.year;
                all.append(m);
            }
        QList<Wikidata::Work> byFame = wiki.value_or(QList<Wikidata::Work>{});
        std::stable_sort(byFame.begin(), byFame.end(), [](const Wikidata::Work &a, const Wikidata::Work &b) { return a.fame > b.fame; });
        QList<MediaItem> known;
        for (const Wikidata::Work &w : byFame) {
            if (known.size() >= 12) break;
            for (const MediaItem &m : all)
                if (m.type == w.type && m.id == w.tmdbId) { known.append(m); break; }
        }
        self->m_credits = newestFirst(all);
        self->m_knownFor = known;
        self->m_loading = false;
        self->m_error = all.isEmpty() && !wiki ? Strings::get("person_error") : QString();
        Q_EMIT self->changed();
    });
}

void PersonModel::resolve(const QVariantMap &map)
{
    const MediaItem item = Json::fromObject<MediaItem>(QJsonObject::fromVariantMap(map));
    const QString key = Media::name(item.type) + ":" + QString::number(item.id);
    if (!item.posterPath.isEmpty() || m_requested.contains(key)) return;
    m_requested.insert(key);
    QPointer<PersonModel> self(this);
    Async::launch([self, item, key]() -> QCoro::Task<void> {
        auto found = co_await App::instance().meta().item(item.type, item.id);
        if (!self) co_return;
        if (found && found->year.isEmpty()) found->year = item.year;
        self->replace(key, found);
    });
}

void PersonModel::replace(const QString &key, const std::optional<MediaItem> &found)
{
    auto apply = [&](QList<MediaItem> &list) {
        for (int i = 0; i < list.size(); ++i) {
            if (Media::name(list[i].type) + ":" + QString::number(list[i].id) != key) continue;
            if (found) list[i] = *found;
            else if (list[i].title.trimmed().isEmpty()) list.removeAt(i--);
        }
    };
    apply(m_credits);
    apply(m_knownFor);
    Q_EMIT changed();
}

QList<MediaItem> PersonModel::newestFirst(QList<MediaItem> items)
{
    std::stable_sort(items.begin(), items.end(), [](const MediaItem &a, const MediaItem &b) {
        if (a.year.isEmpty() != b.year.isEmpty()) return !a.year.isEmpty();
        return a.year > b.year;
    });
    return items;
}

QVariantMap PersonModel::personQml() const { return Json::toMap(m_person); }

QVariantList PersonModel::knownForQml() const
{
    QList<MediaItem> named;
    for (const MediaItem &m : m_knownFor)
        if (!m.title.trimmed().isEmpty()) named.append(m);
    return Json::toList(named);
}

QVariantList PersonModel::creditsQml() const
{
    QList<MediaItem> named;
    for (const MediaItem &m : m_credits)
        if (!m.title.trimmed().isEmpty()) named.append(m);
    return Json::toList(named);
}

QString PersonModel::facts() const
{
    auto date = [](const QString &iso) {
        const QDate d = QDate::fromString(iso.left(10), Qt::ISODate);
        return d.isValid() ? QLocale(Strings::instance().language()).toString(d, QLocale::LongFormat).section(", ", -2) : iso;
    };
    QStringList parts;
    const QString dept = m_person.department;
    if (dept == QLatin1String("Acting")) parts.append(Strings::get("person_dept_acting"));
    else if (dept == QLatin1String("Directing")) parts.append(Strings::get("person_dept_directing"));
    else if (dept == QLatin1String("Writing")) parts.append(Strings::get("person_dept_writing"));
    else if (dept == QLatin1String("Production")) parts.append(Strings::get("person_dept_production"));
    else if (!dept.isEmpty()) parts.append(dept);
    if (!m_person.birthday.isEmpty()) {
        const QString born = date(m_person.birthday);
        if (!m_person.deathday.isEmpty()) parts.append(Strings::get("person_lived", {born, date(m_person.deathday)}));
        else if (!m_person.birthplace.isEmpty()) parts.append(Strings::get("person_born_in", {born, m_person.birthplace}));
        else parts.append(Strings::get("person_born", {born}));
    }
    return parts.join("  ·  ");
}
