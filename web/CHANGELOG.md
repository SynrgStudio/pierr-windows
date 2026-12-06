# Changes to Pierr for Windows' corpus

## 2026-12-06 (0.4.1)

- For Pierr for Windows 0.4.1: Downloads moves to the side bar, under My list, with the number of active downloads
  on its icon. My list keeps only the stats button. Download notifications open it.
- `facts.toml`: version, links, installer size (64.0 MB, unchanged) and SHA-256, the tag list.
  `install-and-updates.md`: file name and the digest's version. `overview.md`: the release list, and where
  Downloads is. `rules.md` (rule 8): 0.4.1.
- What stops being true: "Downloads is a button in My list".
- Pictures: those with the side bar don't show the Downloads item yet. Not retaken.

## 2026-12-06 (0.4.1 pictures)

- Retaken with 0.4.1's side bar (Downloads under My list), in the same state as before (no Stremio account; Tears of
  Steel and Sintel in Continue watching; Tears of Steel at 6:05 on another device for the handoff card): `home.jpg`,
  `home-handoff.jpg`.
- Other pictures with the side bar still lack the Downloads item.

## 2026-12-05 (0.4.0.1)

- For Pierr for Windows 0.4.0.1, a fix release.
- `facts.toml`: version, links, installer size (64.0 MB, unchanged) and SHA-256. `install-and-updates.md`: file
  name and the digest's version. `overview.md`: the release list. `rules.md` (rule 8): 0.4.0.1.
- `player.md`: signed in, the download button always asks where; with no other devices yet the menu has this
  computer and a note on how they show up.
- Not described (a small fix): the ⋮ menus in Continue and Downloads stay open while the pointer goes down to their
  last item (before, they closed on leaving the row, so "Cancel download" couldn't be clicked).
- What stops being true: "with no other devices, the download button downloads here" (only signed out now).

## 2026-12-05 (credits)

- `rules.md`, rule 7: `streams-download-on.jpg` shows Tears of Steel and carries its credit. `settings-devices.jpg`
  shows neither movie.

## 2026-12-05 (0.4.0)

- For Pierr for Windows 0.4.0: "Download on another device".
- `facts.toml`: version, links, installer size (64.0 MB) and SHA-256; new behavior facts `device_shown_days` and
  `send_window_days`; `handoff_check_min` is now 1 (every minute, was 5) and also covers downloads sent here.
- `player.md`: a "Download on another device" section. `android.md`: the shared feature and its one difference (a
  phone with Pierr closed asks for a tap). `overview.md`: the feature and the release list. `install-and-updates.md`:
  file names and the digest's version. `rules.md`: rule 8 says 0.4.0; rule 9 says how the two new pictures were taken.
- New pictures: `streams-download-on.jpg`, `settings-devices.jpg` (a placeholder session, not a real account; made-up
  device names; see the note above them in `facts.toml`).
- What stops being true: "a download can only be started on the device you're using"; "Pierr checks the account
  every 5 minutes".

## 2026-12-05 (0.3.1.1)

- For Pierr for Windows 0.3.1.1, a fix release.
- `facts.toml`: version, links, installer size (63.9 MB, unchanged when rounded) and SHA-256.
- `install-and-updates.md`: the update card shows the release notes in short; file names and the digest's version.
- `overview.md`: the release list. `rules.md` (rule 8): 0.3.1.1.
- Not described (small fixes): the ⋮ menus sized to their text, and two texts that said "phone" now say
  "this computer" (a downloaded video's stream, the Stats note).
- What stops being true: "the update card shows the raw release notes".

## 2026-12-05 (pictures)

- Five pictures of 0.3.1 in `media/`, taken with the tour's data folder and no account (how, in `facts.toml`'s
  pictures section): `home-handoff.jpg` (the "Pick up where you left off" card, missing since 0.2.5),
  `continue-menu.jpg` (Download the rest in Continue's menu, 0.3.1), `downloads-rest.jpg` ("From 6:08 ·
  Downloaded"), `streams-live-seeds.jpg` (live seed counts, 0.3.0) and `player-no-peers.jpg` (Try another stream,
  0.3.0).
- `facts.toml`: a `[media.*]` entry for each. `overview.md`, `player.md`, `streams-and-torrents.md`: their
  "Pictures:" lines. `rules.md` (rule 7): the new pictures in the Tears of Steel and Sintel credit lists.
- Still no picture of the handoff notification (a Windows toast, outside the window) or of the player's devices
  button.

## 2026-12-05 (0.3.1)

- For Pierr for Windows 0.3.1.
- `facts.toml`: version, date, links, installer size (63.9 MB, unchanged when rounded) and SHA-256; new behavior facts
  `rest_margin_pct`, `rest_whole_below_pct`, `rest_head_mb`.
- `overview.md`: "Download the rest" in Continue's menu (only from a little before where it was left, the seek bar's
  floor, the online fallback); the status line lists 0.3.1.
- `install-and-updates.md`, `rules.md` (rule 8): 0.3.1.
- Not in the corpus: the fix for a direct-link download that ran out of disk space (a fix).
- No picture of the menu yet (`--tour` now takes one, `tour-continue-menu.png`, but with test titles).

## 2026-12-04 (0.3.0.1)

- For Pierr for Windows 0.3.0.1, a fix: updates no longer get stuck on "Installing…".
- `facts.toml`: version, links, installer size (63.9 MB, was 63.5: the installer now carries WiX's
  close-the-running-app action) and SHA-256.
- `install-and-updates.md`: the installer closes a Pierr still running and opens Pierr when done; what happened
  before 0.3.0.1.
- `overview.md`, `rules.md` (rule 8): 0.3.0.1.

## 2026-12-04 (0.3.0)

- For Pierr for Windows 0.3.0.
- `facts.toml`: version, date, links, installer size (63.5 MB, unchanged when rounded) and SHA-256; new behavior
  facts `scrape_trackers`, `scrape_per_request`, `no_peers_s`, `tracker_list_days`, `audio_reopen_pause_min`. The
  counts are still 0.2.4's.
- `streams-and-torrents.md`: live seed counts ("20 → 0 seeds"), "Try another stream" after 20 s without a peer, and
  the public trackers now fetched from ngosang/trackerslist; the automatic pick uses the live seed count.
- `player.md`: the audio output reopens when resuming after a long pause.
- `android.md`, `overview.md`, `install-and-updates.md`: the new versions and the shared features.
- `rules.md`: rule 8 says 0.3.0.
- No pictures of the live counts or the "Try another stream" card yet.

## 2026-12-03 (0.2.5)

- For Pierr for Windows 0.2.5.
- `facts.toml`: version, date, links, installer size and SHA-256, status; new behavior facts
  `handoff_window_hours`, `handoff_check_min`, `dht_wait_s`, `torrent_add_tries`. The counts are still 0.2.4's.
- `player.md`: "Keep watching on another device", including the stream that travels in a hidden library record;
  the loading indicator.
- `streams-and-torrents.md`: the torrent engine waits for the DHT, retries hung adds and recovers from a reserved
  port.
- `android.md`, `overview.md`, `install-and-updates.md`: the new versions and the shared feature.
- `rules.md`: rule 8 says 0.2.5.
- No pictures of the new card, notification or button yet.

## 2026-12-02

- First version of the corpus, for Pierr for Windows 0.2.4, the first public release.
- `facts.toml`:
  - project, links (the MSI in the Android repository's releases), the installer's SHA-256, the measuring machine,
    and the app's colors and font (the same `[brand]` as Pierr for Android);
  - the release: installer size, languages, interface texts, lines and files of C++ and QML, unit tests, bundled
    addons and comic sources, libmpv's size;
  - the measurements of 2026-11-28 from `docs/DEVELOPMENT.md` (RTX 3090, hidden desktop), with the earlier
    Compose Desktop version: first frame, video first frame, memory, full screen, scrolling, NVDEC CPU;
  - behavior from the source: skip, volume boost, intro learning, next-episode prefetch and countdown, watched
    threshold, automatic stream choice, torrent cache and warm-up, episode and chapter checks, New episodes /
    Coming soon windows, sagas, image and comic page caches, page slices, updater, mini player.
- `notes/`: overview, install-and-updates, player, streams-and-torrents, reader, cast, decisions (why C++/Qt
  replaced the Compose Desktop version, with the measured comparison), android (what is shared with Pierr for
  Android and what differs), build; `reader-suwayomi.md` as a draft.
- `media/`: the icon and 21 screenshots of 0.2.4 taken on a hidden desktop on 2026-12-02 (English, plus two in
  Spanish).
- `rules.md`.
