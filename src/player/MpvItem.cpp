#include "MpvItem.h"

#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickWindow>

#include <mpv/client.h>
#include <mpv/render_gl.h>

#include <mutex>
#include <vector>

/**
 * The mpv instance, shared by the item (GUI thread) and its renderer (render thread): whichever
 * goes last destroys it. The render context lives on the render thread, with its GL context.
 */
struct MpvCore
{
    mpv_handle *mpv = mpv_create();
    std::mutex lock;
    mpv_render_context *render = nullptr;
    MpvItem *item = nullptr; // null once the item is gone

    ~MpvCore() { mpv_terminate_destroy(mpv); }
};

namespace {
enum Observed : uint64_t { TimePos = 1, Duration, Pause, PausedForCache };

void *procAddress(void *, const char *name)
{
    auto context = QOpenGLContext::currentContext();
    return context ? reinterpret_cast<void *>(context->getProcAddress(name)) : nullptr;
}

/** Called by mpv on its own thread when there is a new frame to draw. */
void onRenderUpdate(void *data)
{
    auto core = static_cast<MpvCore *>(data);
    // set_update_callback(nullptr) waits for this to return, so the item is alive here.
    if (core->item) QMetaObject::invokeMethod(core->item, &QQuickItem::update, Qt::QueuedConnection);
}

class MpvRenderer : public QQuickFramebufferObject::Renderer
{
public:
    explicit MpvRenderer(std::shared_ptr<MpvCore> core) : m_core(std::move(core))
    {
        // On the render thread, with the scene's GL context current.
        mpv_opengl_init_params gl{procAddress, nullptr};
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
            {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        std::lock_guard l(m_core->lock);
        if (!m_core->item) return;
        if (int err = mpv_render_context_create(&m_core->render, m_core->mpv, params); err < 0) {
            qWarning() << "mpv_render_context_create failed:" << mpv_error_string(err);
            m_core->render = nullptr;
            return;
        }
        mpv_render_context_set_update_callback(m_core->render, onRenderUpdate, m_core.get());
    }

    ~MpvRenderer() override
    {
        std::lock_guard l(m_core->lock);
        if (m_core->render) mpv_render_context_free(m_core->render);
        m_core->render = nullptr;
    }

    QOpenGLFramebufferObject *createFramebufferObject(const QSize &size) override
    {
        QOpenGLFramebufferObjectFormat format;
        return new QOpenGLFramebufferObject(size, format);
    }

    void render() override
    {
        std::lock_guard l(m_core->lock);
        if (!m_core->render) return;
        auto fbo = framebufferObject();
        mpv_opengl_fbo target{static_cast<int>(fbo->handle()), fbo->width(), fbo->height(), 0};
        int flip = 0;
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_OPENGL_FBO, &target},
            {MPV_RENDER_PARAM_FLIP_Y, &flip},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        mpv_render_context_render(m_core->render, params);
    }

private:
    std::shared_ptr<MpvCore> m_core;
};
}

QVariantMap MpvTrack::toMap() const
{
    return {{"id", id}, {"type", type}, {"lang", lang}, {"title", title}, {"codec", codec},
        {"external", external}, {"forced", forced}, {"default", isDefault}, {"selected", selected}};
}

MpvItem::MpvItem(QQuickItem *parent) : QQuickFramebufferObject(parent), m_core(std::make_shared<MpvCore>())
{
    m_core->item = this;
    auto mpv = m_core->mpv;
    const QList<QPair<const char *, const char *>> options = {
        {"vo", "libmpv"},
        {"hwdec", "auto-safe"},
        {"config", "no"},
        {"terminal", "no"},
        {"msg-level", "all=warn"},
        {"input-default-bindings", "no"},
        {"osd-level", "0"},
        {"ytdl", "no"},
        {"keep-open", "yes"},
        {"volume-max", "200"},
        {"sub-auto", "no"},
        {"user-agent", "Mozilla/5.0 Pierr"},
        // Network sources: patience with slow torrents. What it reads ahead stays in memory: a
        // minute or two of a typical stream (torrents keep the rest on disk anyway), and a little
        // behind for seeking back.
        {"cache", "yes"},
        {"network-timeout", "60"},
        {"demuxer-max-bytes", "64MiB"},
        {"demuxer-max-back-bytes", "16MiB"},
    };
    for (const auto &[name, value] : options) mpv_set_option_string(mpv, name, value);
}

void MpvItem::componentComplete()
{
    QQuickFramebufferObject::componentComplete();
    auto mpv = m_core->mpv;
    // PIERR_SILENT: no sound for test runs that play on the hidden desktop outside --bench.
    if (m_silent || qEnvironmentVariableIsSet("PIERR_SILENT")) mpv_set_option_string(mpv, "ao", "null");
    mpv_initialize(mpv);
    mpv_observe_property(mpv, TimePos, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, Duration, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, Pause, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(mpv, PausedForCache, "paused-for-cache", MPV_FORMAT_FLAG);
    mpv_request_log_messages(mpv, "warn");
    mpv_set_wakeup_callback(mpv, [](void *item) {
        QMetaObject::invokeMethod(static_cast<MpvItem *>(item), &MpvItem::processEvents, Qt::QueuedConnection);
    }, this);
}

MpvItem::~MpvItem()
{
    mpv_set_wakeup_callback(m_core->mpv, nullptr, nullptr);
    std::lock_guard l(m_core->lock);
    if (m_core->render) mpv_render_context_set_update_callback(m_core->render, nullptr, nullptr);
    m_core->item = nullptr;
    const char *stop[] = {"stop", nullptr};
    mpv_command_async(m_core->mpv, 0, stop);
}

QQuickFramebufferObject::Renderer *MpvItem::createRenderer() const
{
    return new MpvRenderer(m_core);
}

void MpvItem::command(const QStringList &args)
{
    QList<QByteArray> utf8;
    for (const QString &a : args) utf8.append(a.toUtf8());
    std::vector<const char *> list;
    for (const QByteArray &a : utf8) list.push_back(a.constData());
    list.push_back(nullptr);
    mpv_command_async(m_core->mpv, 0, list.data());
}

bool MpvItem::set(const QString &name, const QString &value)
{
    return mpv_set_property_string(m_core->mpv, name.toUtf8().constData(), value.toUtf8().constData()) >= 0;
}

QString MpvItem::get(const QString &name) const
{
    char *value = mpv_get_property_string(m_core->mpv, name.toUtf8().constData());
    if (!value) return {};
    const QString out = QString::fromUtf8(value);
    mpv_free(value);
    return out;
}

double MpvItem::number(const QString &name, double fallback) const
{
    bool ok = false;
    const double n = get(name).toDouble(&ok);
    return ok ? n : fallback;
}

QList<MpvTrack> MpvItem::tracks() const
{
    QList<MpvTrack> out;
    for (const QJsonValue &v : QJsonDocument::fromJson(get("track-list").toUtf8()).array()) {
        const QJsonObject o = v.toObject();
        MpvTrack t;
        t.id = o["id"].toInt();
        t.type = o["type"].toString();
        t.lang = o["lang"].toString();
        t.title = o["title"].toString();
        t.codec = o["codec"].toString();
        t.external = o["external"].toBool();
        t.forced = o["forced"].toBool();
        t.isDefault = o["default"].toBool();
        t.selected = o["selected"].toBool();
        out.append(t);
    }
    return out;
}

void MpvItem::load(const QString &url, double startSeconds, const QVariantMap &headers)
{
    command({"change-list", "http-header-fields", "clr", ""});
    for (auto it = headers.begin(); it != headers.end(); ++it)
        command({"change-list", "http-header-fields", "append", it.key() + ": " + it.value().toString()});
    if (m_started) {
        m_started = false;
        m_startedAt = 0;
        Q_EMIT startedChanged();
    }
    setFileState(FileState::Loading);
    // loadfile <url> <flags> <index> <options>
    command({"loadfile", url, "replace", "-1", startSeconds > 0 ? "start=" + QString::number(startSeconds, 'f', 3) : QString()});
}

void MpvItem::setFileState(FileState state, const QString &error)
{
    m_fileState = state;
    m_error = error;
    Q_EMIT fileStateChanged();
}

void MpvItem::resumed()
{
    // After hours paused, the video went on but the sound only came back minutes later, or after
    // closing and opening the player (seen in other mpv players too): the audio device had gone
    // idle, or was replaced, under an output still open. Opening the output again is what
    // reopening the player did, without leaving.
    const qint64 pausedMs = QDateTime::currentMSecsSinceEpoch() - m_pausedAt;
    if (m_pausedAt > 0 && pausedMs >= kLongPauseMs && m_fileState == FileState::Loaded) {
        qInfo() << "mpv: resumed after" << pausedMs / 60'000 << "min paused, reopening the audio output";
        command({"ao-reload"});
    }
    m_pausedAt = 0;
}

void MpvItem::processEvents()
{
    while (true) {
        mpv_event *event = mpv_wait_event(m_core->mpv, 0);
        if (event->event_id == MPV_EVENT_NONE) break;
        switch (event->event_id) {
        case MPV_EVENT_PROPERTY_CHANGE: {
            auto p = static_cast<mpv_event_property *>(event->data);
            const bool has = p->data != nullptr;
            switch (event->reply_userdata) {
            case TimePos:
                m_position = has && p->format == MPV_FORMAT_DOUBLE ? *static_cast<double *>(p->data) : 0;
                Q_EMIT positionChanged();
                break;
            case Duration:
                m_duration = has && p->format == MPV_FORMAT_DOUBLE ? *static_cast<double *>(p->data) : 0;
                Q_EMIT durationChanged();
                break;
            case Pause: {
                const bool paused = has && *static_cast<int *>(p->data);
                if (paused && !m_paused) m_pausedAt = QDateTime::currentMSecsSinceEpoch();
                else if (!paused && m_paused) resumed();
                m_paused = paused;
                Q_EMIT pausedChanged();
                break;
            }
            case PausedForCache:
                m_buffering = has && *static_cast<int *>(p->data);
                Q_EMIT bufferingChanged();
                break;
            }
            break;
        }
        case MPV_EVENT_START_FILE:
            setFileState(FileState::Loading);
            break;
        case MPV_EVENT_FILE_LOADED:
            setFileState(FileState::Loaded);
            break;
        case MPV_EVENT_PLAYBACK_RESTART:
            if (!m_started) {
                char *hw = mpv_get_property_string(m_core->mpv, "hwdec-current");
                qInfo() << "mpv started, hwdec" << (hw ? hw : "none");
                mpv_free(hw);
                m_started = true;
                m_startedAt = QDateTime::currentMSecsSinceEpoch();
                Q_EMIT startedChanged();
            }
            break;
        case MPV_EVENT_LOG_MESSAGE: {
            // Only the audio output's: what happened to the sound, if it goes missing again.
            auto m = static_cast<mpv_event_log_message *>(event->data);
            const QByteArray prefix(m->prefix);
            if (prefix.startsWith("ao") || prefix == "audio")
                qWarning().noquote() << "mpv" << prefix << QString::fromUtf8(m->text).trimmed();
            break;
        }
        case MPV_EVENT_END_FILE: {
            auto end = static_cast<mpv_event_end_file *>(event->data);
            if (end->reason == MPV_END_FILE_REASON_EOF) setFileState(FileState::Ended);
            else if (end->reason == MPV_END_FILE_REASON_ERROR) setFileState(FileState::Failed, QString::fromUtf8(mpv_error_string(end->error)));
            break;
        }
        default:
            break;
        }
    }
}