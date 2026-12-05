---
title: Pierr for Windows and Pierr for Android
status: stable
updated: 2026-12-05
---

Pierr for Windows is the Windows version of Pierr for Android (`SynrgStudio/pierr-android`). Two separate apps,
one product.

## The same

- **Features:** every feature added to one app is added to the other, in the way that suits each platform. The
  0.3.0 release does for movies and TV what Android 0.12.0 does, with the platform differences in the table
  below, plus the reader.
- **Interface texts:** the Windows app's `strings/` folder is copied from the Android app's string resources
  (`scripts/sync-strings.ps1`), so both say the same things in English, Spanish and Brazilian Portuguese; only
  texts written for the computer (`strings_desktop.xml`) and the reader's (`strings_reader.xml`) are its own.
- **Look:** the same colors, type scale, Inter font and icon (`[brand]` in `facts.toml`; `qml/Theme.qml` copies
  the Android theme).
- **Data:** the same Stremio account (addons, Continue watching, library, watched marks in Stremio's own format,
  checked by unit tests against Stremio's examples on both), the same metadata sources (TMDB's keyless addon or a
  personal key, Wikidata), and the same backup file format: a backup made on one can be imported on the other
  (the Stremio sign-in and the TMDB key are never in it).
- **Keep watching on another device** (Windows 0.2.5, Android 0.11.0): what was stopped on one is offered on the
  other, with the same stream, through the Stremio account's library (`player.md`). Both read and write the same
  hidden record for the stream, so a phone and a PC hand over to each other either way.
- **Download on another device** (Windows 0.4.0, Android 0.14.0): a stream's download button can send it to another
  device of the account, which starts it on its next look at the account (`player.md`). The same hidden records on
  both, so a phone sends to a PC and the other way around. One difference: a PC starts it on its own; a phone with
  Pierr closed shows a notification to tap, since Android doesn't let an app start a download from the background.
- **Live seed counts, Try another stream and the tracker list** (Windows 0.3.0, Android 0.12.0): the same tracker
  scrape, the same 20 s wait before offering another stream, the same rules to choose it, and the same list of
  public trackers (`streams-and-torrents.md`).
- **Rules for automatic choices:** "Play the best stream right away", season downloads and smart downloads choose
  with the same limits and the same order; the next episode prefers the same release; intros are learned the
  same way (same 20–180 s jump in the first 10 minutes).
- **Releases:** both are published in the same GitHub repository's releases: APKs under `v<version>` tags,
  Windows installers under `windows-v<version>` tags, never marked "latest".

## Different, by platform

| | Android | Windows |
|---|---|---|
| Language | Kotlin, Jetpack Compose | C++20, Qt 6 Quick (QML) |
| Player | Media3 (ExoPlayer) with an FFmpeg audio decoder | libmpv |
| Torrents | librqbit in the app, through a thin JNI layer | `rqbit.exe` as a separate process |
| Watching small | picture-in-picture | the mini player, a window always on top |
| Opening files and links | "Open with" and "Share" from other apps | dropping on the window, or starting Pierr with them |
| Play on a TV | Google's Cast library + DLNA written in the app | Cast protocol and DLNA both written in the app |
| Background | foreground services, JobScheduler | the notification area (closing the window can leave Pierr running) |
| Gestures, screen lock, home screen widget, launcher shortcuts | yes | no (mouse, keyboard and media keys instead) |
| Mobile data guard | yes | no |
| Comic and webtoon reader | no | yes (`reader.md`) |
| Install | signed APKs; Obtainium | unsigned per-user MSI |

The reader is the one feature in 0.3.0 that only the Windows app has. The project's rule is that the Android app
gets it too, but that is not in a release yet: don't announce it for Android.

## Versions

The two apps have their own version numbers: Pierr for Android 0.9.0 and Pierr for Windows 0.2.4 were both
published on 2026-12-02; Android 0.11.0 and Windows 0.2.5, which brought "keep watching on another device", on
2026-12-03; Android 0.12.0 and Windows 0.3.0, with live seed counts, "Try another stream" and the tracker list, on
2026-12-04.
