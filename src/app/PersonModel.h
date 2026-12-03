#pragma once

#include "Models.h"

#include <QObject>
#include <QQmlParserStatus>
#include <QSet>
#include <QtQml/qqmlregistration.h>

/**
 * A person's page. With a TMDB key and their TMDB id: one request with everything. Without a key:
 * the addon's search gives a quick list with posters, and Wikidata the full filmography and what
 * the person is best known for; titles only Wikidata knew get their poster as they show up.
 */
class PersonModel : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QString name MEMBER m_name)
    Q_PROPERTY(int personId MEMBER m_personId)
    Q_PROPERTY(QString photo MEMBER m_photo)
    Q_PROPERTY(QString titleImdb MEMBER m_titleImdb)
    Q_PROPERTY(QVariantMap person READ personQml NOTIFY changed)
    Q_PROPERTY(QVariantList knownFor READ knownForQml NOTIFY changed)
    Q_PROPERTY(QVariantList credits READ creditsQml NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    /** "Actor · Born March 3, 1970 in …" */
    Q_PROPERTY(QString facts READ facts NOTIFY changed)
public:
    explicit PersonModel(QObject *parent = nullptr);
    void classBegin() override {}
    void componentComplete() override { load(); }

    Q_INVOKABLE void load();
    /** A title only Wikidata knew: its poster and name in the app's language. */
    Q_INVOKABLE void resolve(const QVariantMap &item);

    QVariantMap personQml() const;
    QVariantList knownForQml() const;
    QVariantList creditsQml() const;
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    QString facts() const;

Q_SIGNALS:
    void changed();

private:
    static QList<MediaItem> newestFirst(QList<MediaItem> items);
    void replace(const QString &key, const std::optional<MediaItem> &found);

    QString m_name;
    int m_personId = -1;
    QString m_photo;
    QString m_titleImdb;
    Person m_person;
    QList<MediaItem> m_knownFor;
    QList<MediaItem> m_credits;
    bool m_loading = true;
    QString m_error;
    QSet<QString> m_requested;
};
