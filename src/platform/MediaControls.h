#pragma once

#include <QObject>
#include <QString>

#include <memory>

class QWindow;

/**
 * Windows' media controls (SystemMediaTransportControls) for what the player plays: the keyboard's
 * and headphones' play, pause, next and stop keys work with Pierr in the background, and Windows'
 * media flyout shows the title, the poster and how far it is. The buttons arrive as signals on the
 * GUI thread.
 */
class MediaControls : public QObject
{
    Q_OBJECT
public:
    explicit MediaControls(QObject *parent = nullptr);
    ~MediaControls() override;

    struct Info
    {
        QString title, subtitle;
        /** An http(s) image for the flyout; others are left out. */
        QString image;
        bool hasNext = false;
    };
    /** Takes the keys for [window]'s video. Does nothing when Windows has no media controls. */
    void show(QWindow *window, const Info &info);
    void setPlaying(bool playing);
    void setHasNext(bool hasNext);
    void setTimeline(qint64 positionMs, qint64 durationMs);
    /** Lets go of the keys (the player closed). */
    void hide();

Q_SIGNALS:
    void playRequested();
    void pauseRequested();
    void nextRequested();
    void stopRequested();
    void seekRequested(qint64 positionMs);

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
