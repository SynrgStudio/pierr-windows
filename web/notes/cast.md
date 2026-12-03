---
title: Play on a TV
status: stable
updated: 2026-12-02
---

No picture: the shots were taken with nothing on the network, and a real TV list would show real device names.

## Using it

- The player's TV button lists **Chromecasts (Google TV too)** and **DLNA smart TVs** on the same network,
  searching for both at once while the list is open.
- Picking one sends what is playing, from the same minute, with the subtitle in use when it comes from an addon
  or a file, converted for the TV and already shifted by the sync set by hand.
- The computer becomes the remote: play and pause, ±10 s and a seek bar that follow the TV's own position, and
  **Watch on the computer**, which stops the TV and carries on in Pierr's player from where the TV was.
- Progress keeps saving from the TV's position, so Continue watching (and the Stremio account) follow along.

## How it works

Written in the app, without Google's Cast SDK (there is none for a Windows desktop app):

- **DLNA:** SSDP finds the TVs; UPnP AVTransport (SOAP over HTTP) plays, pauses, seeks, stops and reads the
  position. Subtitles go as SRT.
- **Chromecast:** found by mDNS, with a `_googlecast._tcp` question that asks for a unicast answer, so the
  answer comes back to the asking socket and nothing has to listen on port 5353. Driven by the Cast protocol:
  JSON messages in a small protobuf envelope over TLS to port 8009 (the device's certificate is its own and is
  not verified). Pierr opens Google's Default Media Receiver and loads the video from the computer, with the
  subtitle as WebVTT. Matroska files are announced as `video/mp4`, which the receiver plays when it knows the
  codecs.
- **The computer as a server** (`cast/LanServer`): a small HTTP server on the computer's network address serves
  the video to the TV, under a random address per item, with byte ranges so the TV can seek: a local file, the
  torrent stream (which itself only listens on 127.0.0.1), a link that needs the addon's headers, and the
  subtitle. Nothing else on the computer is reachable through it.
- Since this means listening on the local network, Windows Firewall may ask about Pierr the first time.

## Tested without a TV

`scripts/fake-tv.py` (a pretend DLNA TV) and `scripts/fake-chromecast.py` (a pretend Chromecast with a throwaway
certificate) run on 127.0.0.1; `pierr.exe --check-cast` plays, pauses, seeks and stops against them and prints
the TV's state. The Chromecast message format and its mDNS answers have unit tests.

## Limits

- What plays depends on the TV's own decoders (MKV, HEVC or DTS may not play on some TVs; the app says so).
- A subtitle track inside the video file isn't sent to the TV.
