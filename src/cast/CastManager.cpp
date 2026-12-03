#include "CastManager.h"

#include "Async.h"
#include "Http.h"

#include <QFileInfo>
#include <QPointer>

#include <algorithm>
#include <climits>

CastManager::CastManager(QObject *parent) : QObject(parent), m_lan(this)
{
    m_discovery.setInterval(8'000);
    connect(&m_discovery, &QTimer::timeout, this, &CastManager::discover);
    m_poll.setInterval(1'000);
    connect(&m_poll, &QTimer::timeout, this, &CastManager::poll);
}

QString CastManager::mimeFor(const QString &name)
{
    const QString ext = QFileInfo(name.section('?', 0, 0)).suffix().toLower();
    if (ext == "mkv") return "video/x-matroska";
    if (ext == "webm") return "video/webm";
    if (ext == "avi") return "video/x-msvideo";
    if (ext == "ts") return "video/mp2t";
    // MOV is MP4's older sibling: TVs play it when told it is MP4.
    return "video/mp4";
}

void CastManager::discover()
{
    if (!m_discovery.isActive()) m_discovery.start();
    if (m_discovering) return;
    m_discovering = true;
    if (m_devices.isEmpty()) {
        m_searching = true;
        Q_EMIT changed();
    }
    QPointer<CastManager> self(this);
    Async::launch([self]() -> QCoro::Task<void> {
        // Both at once: each listens for three seconds.
        auto chromecasts = Async::orDefault(Chromecast::discover());
        QList<DlnaDevice> found = co_await Async::orDefault(Dlna::discover());
        found += co_await chromecasts;
        if (!self) co_return;
        self->found(found);
    });
}

void CastManager::found(const QList<DlnaDevice> &found)
{
    // Kept for the session: a TV that answered once doesn't blink out of the list.
    for (const DlnaDevice &d : found)
        if (std::none_of(m_devices.begin(), m_devices.end(), [&](const DlnaDevice &x) { return x.udn == d.udn; })) m_devices.append(d);
    m_discovering = false;
    m_searching = false;
    Q_EMIT changed();
}

void CastManager::stopDiscovery()
{
    m_discovery.stop();
    m_searching = false;
    Q_EMIT changed();
}

namespace {
/** Loads the video on the TV and starts it (from [startMs] when the TV takes a seek). */
QCoro::Task<void> send(DlnaDevice device, QString url, QString srt, CastMedia media)
{
    co_await Dlna::load(device, url, media.title, media.mime, srt);
    co_await Dlna::play(device);
    if (media.startMs <= 5'000) co_return;
    // Many TVs only take a seek once they are playing.
    for (int attempt = 0; attempt < 10; ++attempt) {
        co_await Async::sleep(1'000);
        if (co_await Async::orDefault(Dlna::state(device)) == QLatin1String("PLAYING")) {
            try {
                co_await Dlna::seek(device, media.startMs);
            } catch (...) {
            }
            co_return;
        }
    }
}
}

QCoro::Task<bool> CastManager::start(DlnaDevice device, CastMedia media)
{
    stopDiscovery();
    m_state = CastState{device};
    m_chromecast.reset();
    Q_EMIT changed();
    const QString ext = media.mime == "video/x-matroska" ? "mkv" : media.mime == "video/webm" ? "webm" : "mp4";
    const QString url = m_lan.publish(media.source, ext);
    QString subtitle;
    if (media.subtitles && !url.isEmpty()) {
        // Chromecasts read WebVTT, DLNA TVs SubRip.
        subtitle = device.cast ? m_lan.publish({LanServer::Item::Kind::Bytes, {}, {}, {}, SubtitleFile::vtt(*media.subtitles).toUtf8(), "text/vtt"}, "vtt")
                               : m_lan.publish({LanServer::Item::Kind::Bytes, {}, {}, {}, SubtitleFile::srt(*media.subtitles).toUtf8(), "application/x-subrip"}, "srt");
    }
    bool ok = !url.isEmpty();
    QPointer<CastManager> self(this);
    if (ok && device.cast) {
        m_chromecast = std::make_unique<ChromecastSession>(device.host, device.port);
        connect(m_chromecast.get(), &ChromecastSession::statusChanged, this, &CastManager::poll);
        // The Default Media Receiver plays Matroska with the codecs it knows when told it is MP4.
        const QString mime = media.mime == QLatin1String("video/x-matroska") ? QStringLiteral("video/mp4") : media.mime;
        ok = co_await m_chromecast->load(url, mime, media.title, media.image, subtitle, media.startMs);
    } else if (ok) {
        try {
            co_await send(device, url, subtitle, media);
        } catch (...) {
            ok = false;
        }
    }
    if (!self || !m_state || m_state->device.udn != device.udn) co_return false;
    m_state->connecting = false;
    if (!ok) {
        m_state->failed = true;
        Q_EMIT changed();
        co_return false;
    }
    m_state->loading = true;
    m_state->positionMs = media.startMs;
    m_failures = 0;
    m_poll.start();
    Q_EMIT changed();
    co_return true;
}

void CastManager::poll()
{
    if (!m_state) return;
    const DlnaDevice device = m_state->device;
    if (device.cast) {
        if (!m_chromecast) return;
        const ChromecastSession::Status &s = m_chromecast->status();
        m_state->playing = s.playerState == QLatin1String("PLAYING");
        m_state->loading = s.playerState == QLatin1String("BUFFERING");
        m_state->positionMs = s.positionMs;
        if (s.durationMs > 0) m_state->durationMs = s.durationMs;
        if (!m_chromecast->connected() && !m_state->connecting) m_state->failed = true;
        Q_EMIT changed();
        return;
    }
    if (m_polling) return;
    m_polling = true;
    QPointer<CastManager> self(this);
    Async::launch([self, device]() -> QCoro::Task<void> {
        bool ok = true;
        std::optional<QPair<qint64, qint64>> pos;
        QString st;
        try {
            pos = co_await Dlna::position(device);
            st = co_await Dlna::state(device);
        } catch (...) {
            ok = false;
        }
        if (!self) co_return;
        self->m_polling = false;
        auto &state = self->m_state;
        if (!state || state->device.udn != device.udn) co_return;
        if (!ok) {
            if (++self->m_failures >= 5) state->failed = true;
        } else {
            self->m_failures = 0;
            state->playing = st == QLatin1String("PLAYING");
            state->loading = st == QLatin1String("TRANSITIONING");
            if (pos) {
                state->positionMs = pos->first;
                if (pos->second > 0) state->durationMs = pos->second;
            }
        }
        Q_EMIT self->changed();
    });
}

void CastManager::togglePause()
{
    if (!m_state) return;
    const bool playing = m_state->playing;
    m_state->playing = !playing;
    Q_EMIT changed();
    const DlnaDevice device = m_state->device;
    if (device.cast) {
        if (m_chromecast) playing ? m_chromecast->pause() : m_chromecast->play();
        return;
    }
    Async::launch([device, playing]() { return playing ? Dlna::pause(device) : Dlna::play(device); });
}

void CastManager::seek(qint64 ms)
{
    if (!m_state) return;
    const qint64 target = std::clamp<qint64>(ms, 0, m_state->durationMs > 0 ? m_state->durationMs : LLONG_MAX);
    m_state->positionMs = target;
    Q_EMIT changed();
    const DlnaDevice device = m_state->device;
    if (device.cast) {
        if (m_chromecast) m_chromecast->seek(target);
        return;
    }
    Async::launch([device, target]() { return Dlna::seek(device, target); });
}

qint64 CastManager::stop()
{
    if (!m_state) return 0;
    const CastState s = *m_state;
    m_poll.stop();
    m_state.reset();
    m_lan.stop();
    Q_EMIT changed();
    if (s.device.cast) {
        if (m_chromecast) {
            m_chromecast->stop();
            // Let go once it has said goodbye.
            m_chromecast.release()->deleteLater();
        }
        return s.positionMs;
    }
    // Told without waiting: the TV may be gone already.
    Async::launch([device = s.device]() { return Dlna::stop(device); });
    return s.positionMs;
}
