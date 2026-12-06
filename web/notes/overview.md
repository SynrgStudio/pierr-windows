---
title: What Pierr for Windows is
status: stable
updated: 2026-12-03
---

Pierr for Windows is a native Windows app for movies and TV shows that works with a Stremio account, plus a
reader for comics and webtoons. It is the Windows version of Pierr for Android (`android.md`): the same features,
the same interface texts and the same kind of data. It is an independent project. Version and date are in
`facts.toml` (`[project]`); 0.2.4 was the first public release.

Pictures: `home.jpg`, `title-movie.jpg`, `title-series.jpg`, `person.jpg`, `search.jpg`, `continue.jpg`,
`settings.jpg`, `continue-menu.jpg` and `downloads-rest.jpg` (Download the rest).

## What it does

- **Browse:** Home with a featured carousel (each title's logo over its artwork) and rows of trending, popular,
  new and genre titles; title pages with seasons, episodes, cast, the saga a movie belongs to and similar titles;
  a page for every actor and director; search. With a TMDB key, also where a title streams legally (TMDB's data,
  from JustWatch).
- **Metadata with nothing to set up:** TMDB through its keyless Stremio addon, plus Wikidata for filmographies
  and sagas. A personal TMDB key is optional.
- **Your Stremio account:** sign in with its email and password (Pierr keeps the session key, not the password)
  and your addons, Continue watching, library ("My list") and watched episodes come along. Changes go back to the
  account, so Stremio and the phone see them too.
- **Streams:** every addon on the account is asked at once; each one's streams appear as soon as it answers,
  sorted and filterable by quality (`streams-and-torrents.md`). Direct links and torrents both play inside the
  app; torrents through rqbit, built in.
- **Its own player (mpv):** audio and subtitle tracks (from the file or from subtitle addons), subtitle sync and
  style, a second subtitle, night mode, clearer dialogue and volume boost, "Skip intro" learned from you, speed,
  a sleep timer, the next episode with a countdown, a mini player that stays on top, keyboard shortcuts, and
  Windows' media keys and media controls (`player.md`).
- **Drop on the window** a video, a `.torrent` file or a magnet link to play it, a subtitle file to add it to
  what is playing, or a comic to read it.
- **Play on a TV:** Chromecasts (Google TV too) and DLNA TVs on the same network (`cast.md`).
- **Keep watching on another device:** stop on the phone and continue on the PC, or the other way around, with
  the same stream; a card on Home and a Windows notification offer it (`player.md`).
- **Download on another device:** a stream's download button can start the download on your phone or another
  computer with Pierr instead, through your Stremio account (`player.md`).
- **Continue tab:** what you're halfway through, new episodes of the series you follow and what's coming soon. A
  Windows notification when a followed series gets a new episode.
- **Downloads** to watch offline: one episode or movie, a whole season, or smart downloads that keep the next
  episode ready; into a folder you choose. Something half watched can save only the rest: Continue's menu has
  **Download the rest**, from a little before where it was left to the end (`rest_margin_pct`% of the file before
  it, plus the file's first `rest_head_mb` MiB, which the player needs; the whole video when less than
  `rest_whole_below_pct`% would be left out). Downloads says where it starts ("From 1:02:00"), and the file takes
  only what was saved on disk. It plays offline from there; the seek bar doesn't go back before the saved part,
  and if the file can't open there, the player switches to the stream online. Downloads has its own place in the
  side bar, under My list, with the number of active downloads on its icon (since 0.4.1; before, a button in My
  list).
- **Automatic choices,** if you want them: "Play the best stream right away" plays the best stream within your
  limits without showing the list.
- **Yours:** stats of what you watch, and a backup file (progress, lists, settings and addons, without the
  Stremio sign-in or the TMDB key) to keep or to move to another computer or to the phone.
- **Reader** for comics and webtoons: CBZ, CBR, CB7 and CBT files and folders of images, and OPDS catalog
  servers the user adds (`reader.md`).
- **In the notification area:** closing the window can leave Pierr running there, so downloads and alerts go on;
  it can start with Windows.
- **Updates from inside the app,** checked against the SHA-256 GitHub publishes (`install-and-updates.md`).
- **English, Spanish and Brazilian Portuguese** (`languages` in `facts.toml`), chosen in Settings or following
  Windows.

## What it doesn't do

- It doesn't host, index or provide any content, and it comes with no stream addons
  (`bundled_stream_addons`). It shows what the addons the user configured return, the same way Stremio does.
  Without addons it still browses everything (the metadata comes from TMDB), but there is nothing to play.
- The reader brings no sources either (`bundled_reader_sources`): it reads the user's own files and the servers
  the user adds.
- No accounts or servers of its own: the Stremio account is the only sign-in, and it is optional.
- It is a 64-bit (x64) Windows build only: no 32-bit Windows, no native ARM build, no macOS or Linux.

## Who it's for

People who use Stremio, or Pierr on their phone, and want a fast, native app on a Windows computer: a big
window, mouse and keyboard, a player that starts quickly, and the same library and progress as everywhere else.

## Status

0.2.4 (2026-12-02) was the first public release, 0.2.5 followed the next day, 0.3.0 and 0.3.0.1 on 2026-12-04, 0.3.1, 0.3.1.1, 0.4.0 and 0.4.0.1 on 2026-12-05, 0.4.1 on 2026-12-06: an unsigned MSI on GitHub Releases, published in the Android repository's
releases (`[project].releases`) and never marked "latest". It is not on the Microsoft Store or any other store.
