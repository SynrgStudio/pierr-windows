# Pierr for Windows

A fast, native movie and TV app for Windows that works with your Stremio account. It's the Windows
version of [Pierr for Android](https://github.com/SynrgStudio/pierr-android), with the same
features and the same data format.

- Metadata and artwork from TMDB, with nothing to set up.
- Your addons, Continue watching, library and watched episodes, synced with Stremio.
- Its own player (mpv) and torrent streaming, built in.

Written in C++ with Qt 6 Quick (QML), libmpv for video and rqbit for torrents.

## Features

- **Home, title pages, actor and director pages, search:** TMDB through its keyless addon, or your
  own TMDB key.
- **Stremio account:** your addons, Continue watching, library and watched marks, kept in sync.
- **Streams** from your account's addons, sorted by debrid cache, quality and seeds, with filters.
- **Player:** audio and subtitle tracks (from the file or subtitle addons), subtitle delay and
  style, a second subtitle, "Skip intro", playback speed, a mini player that stays on top, and
  Windows' media keys and media controls.
- **Drop on the window** a video, a `.torrent` file or a magnet link to play it, or a subtitle file
  to add it.
- **Play on a TV:** Chromecast and DLNA TVs on the same network.
- **Downloads** to watch offline, notifications for new episodes, stats and a backup file.
- **Reader** for comics and webtoons: CBZ, CBR, CB7 and CBT files, and OPDS servers you add
  yourself. Pierr brings no sources.
- **Updates** from GitHub Releases, checked against the published SHA-256.

Available in English, Spanish and Brazilian Portuguese.

Pierr doesn't host or provide any content: it shows what the addons you configure return.

## Install

Download `Pierr-<version>.msi` from the
[Pierr releases](https://github.com/SynrgStudio/pierr-android/releases) (the Windows installers
are published next to the Android ones) and run it. It installs for your user, with no admin
prompt, into `%LOCALAPPDATA%\Pierr`. The installer isn't signed, so Windows SmartScreen may ask
before running it.

Requires Windows 10 or 11, 64-bit.

## Build

Visual Studio 2022 (C++ x64), Qt 6.10.3 and the rest are listed in
[docs/DEVELOPMENT.md](docs/DEVELOPMENT.md). Then:

```powershell
.\scripts\build.ps1     # build\release\pierr.exe
.\scripts\test.ps1      # unit tests
.\scripts\package.ps1   # dist\Pierr-<version>.msi
```

## License

[GPL-3.0-or-later](LICENSE). The installer also carries libmpv (shinchiro's GPL build), Qt 6
(LGPL-3.0), [rqbit](https://github.com/ikatson/rqbit) (Apache-2.0), QCoro (MIT), libarchive,
zlib and liblzma, and the Inter font (SIL Open Font License); see
[installer/NOTICE.txt](installer/NOTICE.txt).
