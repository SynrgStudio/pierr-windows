#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

/** Continue: what is being watched, new episodes of followed series, and those coming soon. */
class ContinueModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    /** New episodes not watched (or started) here. */
    Q_PROPERTY(QVariantList recent READ recent NOTIFY changed)
    Q_PROPERTY(QVariantList upcoming READ upcoming NOTIFY changed)
public:
    explicit ContinueModel(QObject *parent = nullptr);

    QVariantList entries() const;
    QVariantList recent() const;
    QVariantList upcoming() const;

    /** Out of Continue (back to the start, here and in the Stremio account). */
    Q_INVOKABLE void remove(const QVariantMap &entry);
    Q_INVOKABLE void markWatched(const QVariantMap &entry);
    /** "Download the rest": from a little before where it was left to the end, to watch offline. */
    Q_INVOKABLE void downloadRest(const QVariantMap &entry);
    /** Downloaded or downloading already (no "Download the rest" then). */
    Q_INVOKABLE bool hasDownload(const QString &key) const;
    /** Opens a calendar episode's series at its season. */
    Q_INVOKABLE void rememberShow(const QVariantMap &episode);

    /** "just now", "12 min ago", "3 h ago", "yesterday", "4 days ago" or a short date. */
    Q_INVOKABLE static QString ago(double millis);
    /** "Out today", "Out Tuesday"; "Out tomorrow", "Out Thursday, Dec 4". */
    Q_INVOKABLE static QString airLabel(double millis, bool released);

Q_SIGNALS:
    void changed();
};
