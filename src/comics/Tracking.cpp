#include "Tracking.h"

#include "Async.h"
#include "ComicScan.h"
#include "Http.h"
#include "Settings.h"

#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QUrl>

#include <cmath>

namespace {
const QUrl kApi(QStringLiteral("https://graphql.anilist.co"));
/**
 * Pierr's AniList API client (anilist.co/settings/developer), with "https://anilist.co/api/v2/oauth/pin"
 * as its redirect URL. Empty: AniList can't be connected (the settings say so).
 */
constexpr const char *kClientId = "";
}

Tracking::Tracking(SettingsRepository *settings, ReadingRepository *reading, QObject *parent)
    : QObject(parent), m_settings(settings), m_reading(reading)
{
    connect(m_settings, &SettingsRepository::changed, this, &Tracking::changed);
    connect(m_reading, &ReadingRepository::chapterFinished, this, &Tracking::chapterFinished);
}

bool Tracking::configured() const { return qstrlen(kClientId) > 0; }

bool Tracking::connected() const { return !m_settings->current().anilistToken.isEmpty(); }

QString Tracking::user() const { return m_settings->current().anilistUser; }

void Tracking::openSignIn() const
{
    if (!configured()) return;
    QDesktopServices::openUrl(QUrl(QStringLiteral("https://anilist.co/api/v2/oauth/authorize?client_id=%1&response_type=token").arg(kClientId)));
}

QCoro::Task<QJsonObject> Tracking::query(QString text, QJsonObject variables)
{
    Headers headers{{"Accept", "application/json"}};
    const QString token = m_settings->current().anilistToken;
    if (!token.isEmpty()) headers.append({"Authorization", "Bearer " + token.toUtf8()});
    const QJsonDocument answer = co_await Http::instance().postJson(kApi, QJsonDocument(QJsonObject{{"query", text}, {"variables", variables}}), headers, 15'000);
    co_return answer.object().value("data").toObject();
}

void Tracking::signIn(const QString &pasted)
{
    const QString token = pasted.trimmed();
    if (token.isEmpty()) return;
    QPointer<Tracking> self(this);
    Async::launch([self, token]() -> QCoro::Task<void> {
        QString name;
        try {
            const QJsonDocument answer = co_await Http::instance().postJson(kApi, QJsonDocument(QJsonObject{{"query", "query { Viewer { id name } }"}}),
                {{"Accept", "application/json"}, {"Authorization", "Bearer " + token.toUtf8()}}, 15'000);
            name = answer.object().value("data").toObject().value("Viewer").toObject().value("name").toString();
        } catch (const HttpError &) {
        }
        if (!self) co_return;
        if (name.isEmpty()) {
            Q_EMIT self->signInFailed();
            co_return;
        }
        self->m_settings->set("anilistToken", token);
        self->m_settings->set("anilistUser", name);
        Q_EMIT self->signedIn();
    });
}

void Tracking::signOut()
{
    m_settings->set("anilistToken", QString());
    m_settings->set("anilistUser", QString());
}

void Tracking::search(const QString &text)
{
    const int generation = ++m_searchGeneration;
    m_searching = true;
    Q_EMIT resultsChanged();
    QPointer<Tracking> self(this);
    Async::launch([self, text, generation]() -> QCoro::Task<void> {
        QVariantList out;
        try {
            const QJsonObject data = co_await self->query(
                "query($q: String) { Page(perPage: 10) { media(search: $q, type: MANGA) { id title { userPreferred english } coverImage { medium } chapters format startDate { year } } } }",
                {{"q", text}});
            for (const QJsonValue &v : data.value("Page").toObject().value("media").toArray()) {
                const QJsonObject m = v.toObject();
                out.append(QVariantMap{{"id", m.value("id").toInt()}, {"title", m.value("title").toObject().value("userPreferred").toString()},
                                       {"english", m.value("title").toObject().value("english").toString()},
                                       {"cover", m.value("coverImage").toObject().value("medium").toString()}, {"chapters", m.value("chapters").toInt()},
                                       {"format", m.value("format").toString()}, {"year", m.value("startDate").toObject().value("year").toInt()}});
            }
        } catch (const HttpError &) {
        }
        if (!self || generation != self->m_searchGeneration) co_return;
        self->m_results = out;
        self->m_searching = false;
        Q_EMIT self->resultsChanged();
    });
}

QVariantMap Tracking::trackOf(const QString &series) const
{
    const auto t = m_reading->trackOf(series);
    if (!t) return {};
    return {{"mediaId", t->mediaId}, {"title", t->title}, {"cover", t->cover}, {"progress", t->progress}};
}

void Tracking::track(const QString &series, const QVariantMap &media)
{
    TrackedSeries t;
    t.series = series;
    t.mediaId = media.value("id").toInt();
    t.title = media.value("title").toString();
    t.cover = media.value("cover").toString();
    if (t.mediaId <= 0) return;
    m_reading->setTrack(t);
    Q_EMIT changed();
}

void Tracking::untrack(const QString &series)
{
    m_reading->removeTrack(series);
    Q_EMIT changed();
}

void Tracking::pull(const QString &series, const QVariantList &chapters)
{
    const auto t = m_reading->trackOf(series);
    if (!t || !connected()) return;
    QPointer<Tracking> self(this);
    const int mediaId = t->mediaId;
    Async::launch([self, series, chapters, mediaId]() -> QCoro::Task<void> {
        int progress = -1;
        try {
            const QJsonObject data = co_await self->query("query($id: Int) { Media(id: $id) { mediaListEntry { progress } } }", {{"id", mediaId}});
            progress = data.value("Media").toObject().value("mediaListEntry").toObject().value("progress").toInt(-1);
        } catch (const HttpError &) {
        }
        if (!self || progress < 0) co_return;
        ReadingRepository *reading = self->m_reading;
        if (auto t = reading->trackOf(series)) {
            t->progress = std::max(t->progress, progress);
            reading->setTrack(*t);
        }
        for (const QVariant &c : chapters) {
            const QVariantMap chapter = c.toMap();
            const QVariant n = ComicScan::numberIn(chapter.value("title").toString());
            if (!n.isValid() || n.toDouble() > progress) continue;
            const QVariantMap p = reading->progressOf(chapter.value("key").toString());
            if (!p.value("read").toBool()) reading->setRead(chapter, true);
        }
        Q_EMIT self->changed();
    });
}

void Tracking::chapterFinished(const ReadingProgress &progress)
{
    auto t = m_reading->trackOf(progress.series);
    if (!t || !connected()) return;
    const QVariant n = ComicScan::numberIn(progress.title);
    if (!n.isValid()) return;
    const int chapter = int(std::floor(n.toDouble()));
    if (chapter <= t->progress) return;
    t->progress = chapter;
    m_reading->setTrack(*t);
    QPointer<Tracking> self(this);
    const int mediaId = t->mediaId;
    Async::launch([self, mediaId, chapter]() -> QCoro::Task<void> {
        try {
            co_await self->query("mutation($id: Int, $p: Int) { SaveMediaListEntry(mediaId: $id, progress: $p, status: CURRENT) { id progress } }",
                                 {{"id", mediaId}, {"p", chapter}});
        } catch (const HttpError &) {
        }
    });
}
