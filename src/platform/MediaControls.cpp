#include "MediaControls.h"

#include <QCoreApplication>
#include <QDebug>
#include <QPointer>
#include <QWindow>

#define NOMINMAX
#include <windows.h>
#include <systemmediatransportcontrolsinterop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Storage.Streams.h>

#include <chrono>

using namespace winrt::Windows::Media;
using winrt::Windows::Foundation::TimeSpan;
using winrt::Windows::Foundation::Uri;
using winrt::Windows::Storage::Streams::RandomAccessStreamReference;

struct MediaControls::Impl
{
    SystemMediaTransportControls smtc{nullptr};
    HWND window = nullptr;
    winrt::event_token buttons{}, seek{};
    qint64 lastPosition = -1, lastDuration = -1;
};

MediaControls::MediaControls(QObject *parent) : QObject(parent), d(std::make_unique<Impl>()) {}

MediaControls::~MediaControls() { hide(); }

static TimeSpan span(qint64 ms) { return std::chrono::milliseconds(std::max<qint64>(0, ms)); }

void MediaControls::show(QWindow *window, const Info &info)
{
    if (!window) return;
    const auto hwnd = reinterpret_cast<HWND>(window->winId());
    try {
        if (!d->smtc || d->window != hwnd) {
            hide();
            auto interop = winrt::get_activation_factory<SystemMediaTransportControls, ISystemMediaTransportControlsInterop>();
            SystemMediaTransportControls smtc{nullptr};
            winrt::check_hresult(interop->GetForWindow(hwnd, winrt::guid_of<SystemMediaTransportControls>(), winrt::put_abi(smtc)));
            d->smtc = smtc;
            d->window = hwnd;
            // Windows calls these on a thread of its own: the signals go out on the GUI thread.
            QPointer<MediaControls> self(this);
            const auto post = [self](auto emitter) {
                QMetaObject::invokeMethod(qApp, [self, emitter] { if (self) emitter(self.data()); }, Qt::QueuedConnection);
            };
            d->buttons = smtc.ButtonPressed([post](const SystemMediaTransportControls &, const SystemMediaTransportControlsButtonPressedEventArgs &args) {
                switch (args.Button()) {
                case SystemMediaTransportControlsButton::Play: post([](MediaControls *m) { Q_EMIT m->playRequested(); }); break;
                case SystemMediaTransportControlsButton::Pause: post([](MediaControls *m) { Q_EMIT m->pauseRequested(); }); break;
                case SystemMediaTransportControlsButton::Next: post([](MediaControls *m) { Q_EMIT m->nextRequested(); }); break;
                case SystemMediaTransportControlsButton::Stop: post([](MediaControls *m) { Q_EMIT m->stopRequested(); }); break;
                default: break;
                }
            });
            d->seek = smtc.PlaybackPositionChangeRequested([post](const SystemMediaTransportControls &, const PlaybackPositionChangeRequestedEventArgs &args) {
                const qint64 ms = std::chrono::duration_cast<std::chrono::milliseconds>(args.RequestedPlaybackPosition()).count();
                post([ms](MediaControls *m) { Q_EMIT m->seekRequested(ms); });
            });
        }
        auto &smtc = d->smtc;
        smtc.IsEnabled(true);
        smtc.IsPlayEnabled(true);
        smtc.IsPauseEnabled(true);
        smtc.IsStopEnabled(true);
        smtc.IsNextEnabled(info.hasNext);
        smtc.PlaybackStatus(MediaPlaybackStatus::Changing);
        auto updater = smtc.DisplayUpdater();
        updater.ClearAll();
        updater.Type(MediaPlaybackType::Video);
        updater.VideoProperties().Title(winrt::hstring(reinterpret_cast<const wchar_t *>(info.title.utf16())));
        updater.VideoProperties().Subtitle(winrt::hstring(reinterpret_cast<const wchar_t *>(info.subtitle.utf16())));
        if (info.image.startsWith(QLatin1String("http")))
            updater.Thumbnail(RandomAccessStreamReference::CreateFromUri(Uri(winrt::hstring(reinterpret_cast<const wchar_t *>(info.image.utf16())))));
        updater.Update();
        d->lastPosition = d->lastDuration = -1;
    } catch (const winrt::hresult_error &e) {
        qWarning().noquote() << "media controls:" << Qt::hex << uint(e.code()) << QString::fromWCharArray(e.message().c_str());
        d->smtc = nullptr;
        d->window = nullptr;
    }
}

void MediaControls::setPlaying(bool playing)
{
    if (!d->smtc) return;
    try {
        d->smtc.PlaybackStatus(playing ? MediaPlaybackStatus::Playing : MediaPlaybackStatus::Paused);
    } catch (const winrt::hresult_error &) {
    }
}

void MediaControls::setHasNext(bool hasNext)
{
    if (!d->smtc) return;
    try {
        d->smtc.IsNextEnabled(hasNext);
    } catch (const winrt::hresult_error &) {
    }
}

void MediaControls::setTimeline(qint64 positionMs, qint64 durationMs)
{
    if (!d->smtc || durationMs <= 0) return;
    if (durationMs == d->lastDuration && std::abs(positionMs - d->lastPosition) < 900) return;
    d->lastPosition = positionMs;
    d->lastDuration = durationMs;
    try {
        SystemMediaTransportControlsTimelineProperties timeline;
        timeline.StartTime(span(0));
        timeline.MinSeekTime(span(0));
        timeline.Position(span(positionMs));
        timeline.MaxSeekTime(span(durationMs));
        timeline.EndTime(span(durationMs));
        d->smtc.UpdateTimelineProperties(timeline);
    } catch (const winrt::hresult_error &) {
    }
}

void MediaControls::hide()
{
    if (!d->smtc) return;
    try {
        d->smtc.ButtonPressed(d->buttons);
        d->smtc.PlaybackPositionChangeRequested(d->seek);
        d->smtc.DisplayUpdater().ClearAll();
        d->smtc.DisplayUpdater().Update();
        d->smtc.PlaybackStatus(MediaPlaybackStatus::Closed);
        d->smtc.IsEnabled(false);
    } catch (const winrt::hresult_error &) {
    }
    d->smtc = nullptr;
    d->window = nullptr;
}
