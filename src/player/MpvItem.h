#pragma once

#include <QQuickFramebufferObject>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>

struct MpvCore;

/** A track of the open file, as mpv lists it. */
struct MpvTrack
{
    int id = 0;
    QString type, lang, title, codec;
    bool external = false, forced = false, isDefault = false, selected = false;
    QVariantMap toMap() const;
};

/**
 * The video, drawn by libmpv into a texture of Qt Quick's own scene (mpv's render API, OpenGL):
 * the player's controls are ordinary QML items on top, and the video resizes in the same frame
 * as the rest of the window.
 */
class MpvItem : public QQuickFramebufferObject
{
    Q_OBJECT
    QML_ELEMENT
    /** No audio output at all (tests): set before the item is complete. */
    Q_PROPERTY(bool silent MEMBER m_silent)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool buffering READ buffering NOTIFY bufferingChanged)
    /** The first frame of the current file is on screen. */
    Q_PROPERTY(bool started READ started NOTIFY startedChanged)
    Q_PROPERTY(FileState fileState READ fileState NOTIFY fileStateChanged)
    Q_PROPERTY(QString error READ error NOTIFY fileStateChanged)

public:
    enum class FileState { Idle, Loading, Loaded, Ended, Failed };
    Q_ENUM(FileState)

    explicit MpvItem(QQuickItem *parent = nullptr);
    ~MpvItem() override;

    Renderer *createRenderer() const override;

    /** Opens [url] from [startSeconds], with HTTP [headers] for it. */
    Q_INVOKABLE void load(const QString &url, double startSeconds = 0, const QVariantMap &headers = {});
    /** An mpv command, run without waiting. */
    Q_INVOKABLE void command(const QStringList &args);
    /** Sets a property now; false if mpv refused it. */
    Q_INVOKABLE bool set(const QString &name, const QString &value);
    Q_INVOKABLE QString get(const QString &name) const;
    double number(const QString &name, double fallback = 0) const;
    bool flag(const QString &name) const { return get(name) == QLatin1String("yes"); }
    QList<MpvTrack> tracks() const;
    /** Milliseconds since the epoch of the current file's first frame (0 until then). */
    qint64 startedAt() const { return m_startedAt; }

    Q_INVOKABLE void togglePause() { command({"cycle", "pause"}); }
    Q_INVOKABLE void seek(double seconds) { command({"seek", QString::number(seconds, 'f', 3), "absolute"}); }
    Q_INVOKABLE void seekBy(double seconds) { command({"seek", QString::number(seconds, 'f', 3), "relative"}); }
    Q_INVOKABLE void stop() { command({"stop"}); }

    double position() const { return m_position; }
    double duration() const { return m_duration; }
    bool paused() const { return m_paused; }
    bool buffering() const { return m_buffering; }
    bool started() const { return m_started; }
    FileState fileState() const { return m_fileState; }
    QString error() const { return m_error; }

Q_SIGNALS:
    void positionChanged();
    void durationChanged();
    void pausedChanged();
    void bufferingChanged();
    void startedChanged();
    void fileStateChanged();

protected:
    void componentComplete() override;

private:
    void processEvents();
    void setFileState(FileState state, const QString &error = {});
    /** Playback went on after a pause: reopens the audio output if the pause was long. */
    void resumed();

    /** A pause this long (wall clock, so the PC's sleep counts) reopens the audio output. */
    static constexpr qint64 kLongPauseMs = 5 * 60'000;

    std::shared_ptr<MpvCore> m_core;
    bool m_silent = false;
    double m_position = 0;
    double m_duration = 0;
    bool m_paused = false;
    bool m_buffering = false;
    bool m_started = false;
    qint64 m_startedAt = 0;
    /** When the current pause began (0 while playing). */
    qint64 m_pausedAt = 0;
    FileState m_fileState = FileState::Idle;
    QString m_error;
};
