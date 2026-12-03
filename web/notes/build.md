---
title: Stack and build
status: stable
updated: 2026-12-02
---

## Stack

| Part | What |
| --- | --- |
| Language | C++20 (`cpp_files` files, `cpp_lines` lines) and QML (`qml_files` files, `qml_lines` lines) |
| UI | Qt 6.10 Quick (QML) on OpenGL, plain Qt Quick items (no Qt Quick Controls or Dialogs), Inter typeface |
| Async | QCoro (C++20 coroutines over Qt) |
| Player | libmpv (shinchiro's GPL build of mpv), drawn into the Qt Quick scene through mpv's render API |
| Torrents | rqbit (`rqbit.exe`, Rust), a separate process driven over its HTTP API on 127.0.0.1 |
| Comics | libarchive with zlib and liblzma, built from pinned sources as static libraries |
| Network | Qt Network, with disk caches for API answers and images |
| Storage | small JSON files, mapped to C++ types through Qt's property system (`core/Json`); no database |
| Windows | WinRT's SystemMediaTransportControls, the notification area icon, job objects, Windows' own file dialogs |
| TV | DLNA (SSDP + UPnP AVTransport) and the Cast protocol (mDNS + TLS + protobuf envelope), both written in the app |
| Installer | WiX 5, per-user MSI |
| Target | Windows 10 and 11, x64 |

## Building

Visual Studio 2022 (C++ x64 tools), Qt 6.10.3 for MSVC 2022 x64 with `qtimageformats` (posters are WebP), CMake
and Ninja. The rest (libmpv, rqbit checked against its SHA-256, libarchive, QCoro) is fetched or built by the
scripts. The steps are in `docs/DEVELOPMENT.md`.

```powershell
.\scripts\build.ps1     # Release build in build\release, runnable in place
.\scripts\test.ps1      # unit tests
.\scripts\package.ps1   # dist\Pierr-<version>.msi and its SHA-256
```

- The version is set once, in `CMakeLists.txt`; the program's file version, the installer and the updater read it.
- `pierr.exe` carries a Windows version resource: Windows Installer never replaces a file that has a version with
  one that has none.

## Tests and checks

- **Unit tests** (`unit_tests`, Qt Test): Stremio's watched-marks format against Stremio's own examples,
  subtitle files (SRT, WebVTT, ASS, old encodings) and intro learning, magnet links and `.torrent` files, the
  torrent piece ranges behind the seek bar, Chromecast messages and mDNS answers, comic archives (every format,
  RAR 4 and 5), comic folders as series, OPDS feeds, and pasted links.
- **`--bench`** measures startup, scrolling Home, the player (a CC BY open movie, without sound), full screen,
  the mini player and memory, on a hidden desktop (`facts.toml`, measured section).
- **`--tour`** takes a screenshot of every screen on a hidden desktop, with its own data folder.
- **`--check-data <folder>`** reads every data file the way the app does and writes it back, to compare with the
  originals: the check that the data format didn't change.
- **`--check-cast`** drives a pretend DLNA TV or Chromecast (`scripts/fake-tv.py`,
  `scripts/fake-chromecast.py`) on 127.0.0.1.
- **`scripts/fake-opds.py`** is a pretend OPDS server over a folder of comics, on 127.0.0.1, for the reader.
- Nothing in the tests listens on the local network, and nothing that opens a window appears on the visible
  desktop.

## License

GPL-3.0-or-later. The installer also carries libmpv (GPL build), Qt 6 (LGPL-3.0), rqbit (Apache-2.0), QCoro
(MIT), libarchive, zlib, liblzma and the Inter font (SIL Open Font License), listed with their licenses and
sources in `installer/NOTICE.txt`.
