---
title: Streams, addons and torrents
status: stable
updated: 2026-12-02
---

Pictures: `streams.jpg`, `settings.jpg` (the addon list), `streams-live-seeds.jpg` (live seed counts),
`player-no-peers.jpg` (Try another stream).

## Where streams come from

- **Addons on the Stremio account**, in the account's order, once signed in.
- **Addons added by URL** in Settings (a `manifest.json` address or a `stremio://` link).
- The app itself only adds OpenSubtitles v3, for subtitles. It ships no stream addons (`bundled_stream_addons`).
- Each addon can be turned off or removed in Settings.

## Asking the addons

Every enabled addon that serves streams for that kind of title is asked at the same time, and each one's results
appear as soon as it answers; a slow or broken addon shows its own state ("no response") and doesn't hold the
others back. Addon manifests are kept for 6 hours (`core/Http`).

## Reading and sorting the results

Addons describe streams in free text. The app reads it into:

- **Quality:** 4K, 1080p, 720p, SD or unknown, from the name, description or file name.
- **Size**, **seeds** and **source** when the text has them.
- **Tags:** DV, HDR, HEVC, AV1, 10bit, Atmos, REMUX, BluRay, WEB, Multi, CAM and others.
- **Debrid cache:** whether a debrid service the user set up in that addon already has it (a lightning mark).

Order within each addon: already cached on a debrid service first, CAM recordings last, then by quality, then by
seeds. Chips filter by quality (All, 4K, 1080p, 720p, Other).

## Live seed counts

The seeds an addon shows are what it saw when it indexed the torrent, sometimes months ago. Since 0.3.0, as the
list loads, Pierr asks `scrape_trackers` large public trackers how many seeds each torrent has right now (a UDP
"scrape", up to `scrape_per_request` torrents per request, about half a second for a whole list) and shows both:
"20 → 0 seeds". A torrent with no seeds now is faded, and the automatic choice goes by the live count.

- A tracker only counts the peers that announce to it, so a 0 is almost always a dead torrent, but not always.

## Continue with the same stream

If a title was started in the app, the panel starts with "Continue with the same stream" and the minute it
stopped at; Continue in the app skips the panel altogether. The title page keeps a **Streams** button to pick
another one.

## Play the best stream right away

An option in Settings → Playback. "Watch now" then skips the list and plays the best stream within the user's
limits: highest quality (4K, 1080p or 720p) and largest file (any, 2, 5 or 10 GB). It never takes a CAM
recording, an external link or a torrent with no seeds; it keeps the release of the episode before (Stremio's
`bingeGroup`); then it prefers cached on a debrid service, the higher quality, enough seeds, and the smaller file. Seeds are the
live count where a tracker answered (since 0.3.0).

- It waits for every addon, or `auto_pick_wait_s` s once it has a good stream, and never more than
  `auto_pick_max_s` s. Season downloads and smart downloads choose with the same rules.

## Kinds of stream

- **Direct links** play as they are.
- **Torrents** play through the built-in engine (below).
- **External links** (an addon that points to a website) are listed but can't be played in the app.
- **Dropped on the window:** a magnet link or a `.torrent` file plays in the player, without a title page (and
  without keeping progress, since there is no title to keep it for). The same goes for a second Pierr started
  with a file or a link: it hands them to the one already open and quits.

## The torrent engine

- **rqbit**, a BitTorrent engine written in Rust, shipped as `rqbit.exe` next to Pierr and started only when a
  torrent is first needed. It runs as a separate process inside a Windows job object, so it never outlives Pierr.
- Pierr drives it over rqbit's own HTTP API, which listens on `127.0.0.1` only: add the magnet, pick the file,
  read the progress. The player streams the file from rqbit's local URL while it downloads, and rqbit fetches
  first the pieces the player asks for.
- **Starting:** right after rqbit starts, Pierr waits until its DHT has found some peers (at most `dht_wait_s` s,
  usually well under a second) before adding the first torrent, and a magnet add that hangs is tried again
  (`torrent_add_tries` tries). If Windows has reserved the port rqbit used last time (Hyper-V and WSL reserve port
  ranges), rqbit can't start; Pierr notices and starts it with a new port. Before 0.2.5, a torrent opened right
  after Pierr started, for example from the "keep watching" card, could stay on "Connecting".
- Many torrent results come without trackers; public trackers are added to every torrent, as Stremio does. Since
  0.3.0 they come from ngosang/trackerslist's "best" list (trackers that answered its daily check), fetched when
  the engine starts and kept `tracker_list_days` days; until then, or if it can't be fetched, the list built into
  the app is used.
- **Nobody sharing it:** when a torrent finds no peer in `no_peers_s` s, the player offers **Try another stream**
  (or keep waiting). It picks one from the same addons: the same quality first, never one already tried, a CAM
  recording or a torrent with no live seeds. New in 0.3.0.
- **Warming up:** resting the mouse on a torrent in the list starts fetching it, so it plays sooner if picked;
  unpicked, it stops after `torrent_warm_s` s (at most two at a time).
- **The seek bar** shows what is already there: mpv's own cache, plus, for a torrent, rqbit's piece bitmap
  (`GET /torrents/{id}/haves`) turned into ranges of the file.
- **Cache limits:** torrent data lives in the cache folder. When the engine starts, folders untouched for
  `torrent_cache_idle_days` days are deleted, then the oldest until the rest fits in `torrent_cache_gib` GiB.
  Torrent metadata files untouched for 60 days are deleted too. A torrent opened again while its data is still
  there reuses it.
- **Downloads** of torrents use the same engine and are moved into the downloads folder when complete.

## Not done in 0.3.0

- No limit on torrent upload, and no special handling of metered connections (the Android app has one).
