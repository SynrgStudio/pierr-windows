#pragma once

#include "Reading.h"

#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <QCoro/QCoroTask>

class SettingsRepository;

/**
 * Reading progress on AniList: a series of the reader is matched with its AniList entry by hand;
 * finishing a chapter moves the entry's progress up, and opening the series marks the chapters
 * read elsewhere (on another device, or in another app) as read here. The account connects with
 * AniList's "PIN" sign-in: the browser shows a token, the user pastes it.
 */
class Tracking : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    /** Pierr has an AniList client (its id is built in). */
    Q_PROPERTY(bool configured READ configured CONSTANT)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(QString user READ user NOTIFY changed)
    /** The last search: {id, title, cover, chapters, year, format}. */
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY resultsChanged)
public:
    Tracking(SettingsRepository *settings, ReadingRepository *reading, QObject *parent = nullptr);

    bool configured() const;
    bool connected() const;
    QString user() const;
    QVariantList results() const { return m_results; }
    bool searching() const { return m_searching; }

    /** AniList's sign-in page, in the browser. */
    Q_INVOKABLE void openSignIn() const;
    /** Checks the pasted token and keeps it. */
    Q_INVOKABLE void signIn(const QString &token);
    Q_INVOKABLE void signOut();
    Q_INVOKABLE void search(const QString &text);
    /** The AniList entry [series] goes with: {mediaId, title, cover, progress}, or empty. */
    Q_INVOKABLE QVariantMap trackOf(const QString &series) const;
    Q_INVOKABLE void track(const QString &series, const QVariantMap &media);
    Q_INVOKABLE void untrack(const QString &series);
    /** Marks [chapters] (the series' chapter maps, with key and title) up to AniList's progress as read. */
    Q_INVOKABLE void pull(const QString &series, const QVariantList &chapters);

    /** A chapter got to its end: AniList's progress follows. */
    void chapterFinished(const ReadingProgress &progress);

Q_SIGNALS:
    void changed();
    void resultsChanged();
    void signInFailed();
    void signedIn();

private:
    QCoro::Task<QJsonObject> query(QString text, QJsonObject variables = {});

    SettingsRepository *m_settings;
    ReadingRepository *m_reading;
    QVariantList m_results;
    bool m_searching = false;
    int m_searchGeneration = 0;
};
