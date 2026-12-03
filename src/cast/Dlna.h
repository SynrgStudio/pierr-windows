#pragma once

#include <QList>
#include <QString>

#include <QCoro/QCoroTask>

#include <optional>

/** A TV on the network: a UPnP media renderer (with the address that takes its commands) or a
 *  Chromecast ([cast], at [host]:[port]). */
struct DlnaDevice
{
    QString udn, name, avTransport;
    bool cast = false;
    QString host;
    quint16 port = 8009;
};

/**
 * DLNA, the open standard most smart TVs speak (Samsung, LG, Sony, Philips, Hisense…): SSDP to
 * find them on the network, then UPnP's AVTransport over plain HTTP + SOAP to play, pause, seek and
 * read the position. The TV fetches the video from LanServer.
 */
namespace Dlna {
/** Asks the network for media renderers for [timeoutMs] and describes each one that answers. */
QCoro::Task<QList<DlnaDevice>> discover(int timeoutMs = 3'000);
QCoro::Task<std::optional<DlnaDevice>> describe(QString location);
QCoro::Task<void> load(DlnaDevice device, QString url, QString title, QString mime, QString subtitleUrl);
QCoro::Task<void> play(DlnaDevice device);
QCoro::Task<void> pause(DlnaDevice device);
QCoro::Task<void> stop(DlnaDevice device);
QCoro::Task<void> seek(DlnaDevice device, qint64 ms);
/** Position and duration in ms (null when the TV doesn't say). */
QCoro::Task<std::optional<QPair<qint64, qint64>>> position(DlnaDevice device);
/** PLAYING, PAUSED_PLAYBACK, STOPPED, TRANSITIONING or NO_MEDIA_PRESENT. */
QCoro::Task<QString> state(DlnaDevice device);
}
