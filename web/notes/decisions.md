---
title: Why it is built the way it is
status: stable
updated: 2026-12-02
---

The choices that shaped the Windows app, each with the reason. Numbers referenced here are facts in `facts.toml`.

## C++ and Qt Quick instead of Compose Desktop

The first Windows version (0.1.x) was written with Compose Desktop, reusing the Android app's Kotlin. It was
never released publicly. 0.2 rewrote it in C++20 with Qt 6 Quick (QML), libmpv and rqbit; it does what the
Compose version did and reads and writes the same data files.

Measured on the same machine (an RTX 3090, release builds on a hidden desktop, 2026-11-28; `docs/DEVELOPMENT.md`):

| | Compose version | 0.2 (C++/Qt) |
|---|---|---|
| Launch to first frame | `first_frame_compose_s` s | `first_frame_s_min`–`first_frame_s_max` s (`first_frame_busy_s` s with the CPU busy) |
| Click to the video's first frame | `video_first_frame_compose_s` s | `video_first_frame_s_min`–`video_first_frame_s_max` s |
| Memory with Home open (working set) | about `memory_home_compose_mb` MB | about `memory_home_mb` MB |
| Going full screen | several windows, flashes | first frame at the new size in `fullscreen_frame_ms_min`–`fullscreen_frame_ms_max` ms, video included |
| Scrolling Home | not measured | `home_scroll_fps` fps, no frame over `home_scroll_max_frame_ms` ms |

- **Why:** a desktop video app is judged by how fast it opens, how much memory it holds while it sits in the
  notification area, and whether the video and its controls behave as one window. The Compose version ran on the
  JVM, which it paid for at every start and in memory, and its video (mpv through JNA) lived in a native window of
  its own with the controls in another window over it, so resizing and full screen moved several windows and
  flashed.
- **What the Compose version did better:** it shared Kotlin code with the Android app. The C++ version shares
  the interface texts (`strings/`, synced from the Android app), the data format and the behavior, but not the
  code: each feature is written twice (`android.md`).
- **Video first frame** is about the same in both (`video_first_frame_*`): it is mostly the network and mpv.

## The video is part of the scene

`MpvItem` draws mpv's frames into an OpenGL texture of the Qt Quick scene (mpv's render API), on Qt's render
thread. That is why Pierr runs Qt on OpenGL.

- **Why:** one scene means the controls, panels, subtitles and video resize and redraw in the same frame. No
  second window to keep in place, nothing flashing.

## Startup work kept off the first frame

- **libmpv is delay-loaded** (`libmpv_mib` MiB): it is read from disk the first time the player opens.
- **The GPU driver is loaded on a background thread at launch** (`Native::warmUpGpu`). When Qt creates the window
  it asks Direct3D 9 about the GPU, and on NVIDIA the driver loader then verifies the driver's signature (about
  300 ms) every time the driver loads; a Direct3D 9 object opened early on another thread, and kept, keeps the
  driver loaded, and the OpenGL driver is preloaded on a second thread. The first frame went from about
  `first_frame_before_warmup_s` s to about 0.5 s.
- **No Qt Quick Controls or Dialogs:** the interface is built from plain Qt Quick items, and the folder and file
  dialogs are Windows' own. Those two modules were more than 1,200 files in the installer.
- Images are decoded at the size they are shown, and API answers are kept on disk (TMDB 1 hour, addon catalogs 3
  hours, addon manifests 6 hours, Wikidata 7 days), which also lets screens open offline from what was kept.

## Torrents in a separate process, over HTTP

rqbit runs as its own process (`rqbit.exe`), inside a Windows job object so it dies with Pierr, and is driven
through its HTTP API on 127.0.0.1.

- **Why:** the same as on Android: the player plays a torrent from a local URL like any other stream, and a
  crash in the engine can't take the app down. It is started only when a torrent is first needed.

## The Stremio account is the backend; no stream addons included

The same choices as Pierr for Android: no Pierr accounts or servers, the user's Stremio account holds addons,
progress and the library, and the app adds only OpenSubtitles v3 by itself (`bundled_stream_addons`). Metadata
comes from TMDB's keyless addon, with Wikidata for filmographies and sagas, so no API key ships in the program.

## Casting without Google's SDK

There is no Cast SDK for a Windows desktop app, so the Cast protocol (TLS, a protobuf envelope, JSON messages)
and mDNS discovery are written in the app, next to DLNA (`cast.md`).

## Installed per user, without admin

The MSI installs into `%LOCALAPPDATA%\Pierr`, so installing and updating never ask for administrator rights, and
the in-app updater can run the next installer silently (`install-and-updates.md`).

## Tests that open windows stay off the screen

`--bench` (startup, scrolling, the player and memory, measured) and `--tour` (a screenshot of every screen) run on
a separate, never-shown Windows desktop (`scripts/hidden-desktop.ps1`), with their own data folders and nothing
listening on the network.

- **Why:** they would otherwise take the focus from whoever is at the computer, and the numbers would depend on
  what else is on screen.
