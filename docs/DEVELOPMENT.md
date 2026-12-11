# Pierr for Windows (C++ / Qt): development

Pierr's Windows app in C++: Qt 6 Quick (QML) for the interface, libmpv for video, and rqbit for
torrents. It replaces the Compose Desktop version (0.1.x) and does what it did, reading and writing
the same data.

## Setup (once)

- Visual Studio 2022 with the C++ x64 tools.
- Qt 6.10.3 (MSVC 2022 x64) in `C:\Qt`, with `qtimageformats` (posters are WebP). CMake and Ninja
  come from the same Python venv:
  ```powershell
  py -m venv C:\Qt\buildtools
  C:\Qt\buildtools\Scripts\python -m pip install aqtinstall cmake ninja
  C:\Qt\buildtools\Scripts\aqt install-qt windows desktop 6.10.3 win64_msvc2022_64 -O C:\Qt -m qtimageformats
  ```
  - aqtinstall 3.3 cannot read Qt 6.11+ from the mirrors yet.
  - `PIERR_QT` overrides the Qt folder.
- `.\scripts\fetch-deps.ps1` gets the dependencies (the build runs it when they are missing):
  - libmpv into `deps/mpv`: the DLL, its headers, and an MSVC import library made from its exports;
  - rqbit into `deps/rqbit`, checked against its sha256;
  - libarchive, with zlib and liblzma, built from pinned sources into `deps/archive` as static
    libraries (`build-archive.ps1`). Nobody publishes Windows builds of it.
- QCoro (C++20 coroutines over Qt) comes through CMake's FetchContent.

## Commands

| | |
|---|---|
| `.\scripts\build.ps1` | Release build in `build\release`, runnable in place (windeployqt, libmpv, rqbit). `-Clean` starts over. With `PIERR_BUILD_DIR` set (for example a Dev Drive), `build\` is a junction to it, made by `scripts\env.ps1`; delete a plain `build\` folder to switch. |
| `.\scripts\test.ps1` | Unit tests (`tests\*Test.cpp`, Qt Test). |
| `.\scripts\package.ps1` | The installer, `dist\Pierr-<version>.msi`, and its sha256. |
| `.\scripts\hidden-desktop.ps1 -Program build\release\pierr.exe -Arguments '--bench'` | Startup, scrolling, the player and memory, measured. Writes `bench.json` and screenshots to `%APPDATA%\Pierr-bench`. |
| `... -Arguments '--tour'` | A screenshot of every screen (`tour-*.png` in `%APPDATA%\Pierr-tour`). Several arguments go separately (`-Arguments '--tour', '--tour-stores'`): one string with a space arrives as one argument, and Pierr then opens on the real data. |
| `.\scripts\sync-strings.ps1` | Copies the interface text from the Android app (`strings/` is committed). |
| `. .\scripts\env.ps1` | MSVC, Qt, CMake and Ninja on PATH for the shell. |

- The version is `project(Pierr VERSION …)` in `CMakeLists.txt`. The installer and the in-app
  updater both read it.
  - **Every installer you hand over gets a new version.** Small fixes bump the fourth number
    (0.2.0 → 0.2.0.1 → 0.2.0.2); features bump the third.
  - Windows Installer ignores the fourth number when it compares versions. `AllowSameVersionUpgrades`
    and `REINSTALLMODE` still make 0.2.0.1 replace 0.2.0; the updater compares all four.
- rqbit at startup (`TorrentEngine::ensureStarted`):
  - Its saved DHT port (`%LOCALAPPDATA%\rqbit\dht\cache\dht.json`) can land in a UDP range Windows
    reserves (Hyper-V, WSL; `netsh int ipv4 show excludedportrange protocol=udp`): error 10013. Pierr
    moves that file to `dht.json.old` and starts again, so rqbit picks a new port; only then the
    fallback without DHT persistence.
  - It counts as started once its DHT has nodes (up to 8 s). A magnet added the moment rqbit comes up
    can hang without peers: a handoff right after opening Pierr did, twice, while the same add a
    few seconds later took 2 s.
  - Adds from a magnet wait 30 s and retry, three times. An abandoned add holds nothing up in rqbit.
- Trackers added to every magnet (`torrent/TrackerList`): ngosang/trackerslist's "best" list
  (GitHub, then two mirrors), fetched when rqbit starts and kept 3 days in
  `torrent-state/trackers.txt`; until then, or if it can't be read, `kDefaultTrackers`.
- Live seed counts (`torrent/TrackerScrape`): a UDP scrape (BEP 15) of four public trackers, up to
  70 torrents per request, about 0.5 s. The sources list shows "20 → 0 seeds" (the addon's count,
  then now); the automatic pick and the player's "Try another stream" (`stremio/StreamFallback`,
  offered after 20 s loading without a peer) use the live one. Trackers only count peers that
  announce to them, and an add of a dead torrent can show up as 1 seed for a while.
- `PIERR_SILENT=1` plays without sound (mpv `ao=null`) outside `--bench`, for test runs that play on
  the hidden desktop with `PIERR_DATA` set to a throwaway folder.
- `pierr.log` in the data folder has Qt's warnings and QML errors, rqbit's warnings and how long each torrent took to add: the app has no console. The run before is in `pierr.previous.log`.

## Rules

- **Tests that open windows run on the hidden desktop** (`scripts\hidden-desktop.ps1`), never on
  the visible one: they would take the focus. mpv plays without audio output there (`ao=null`).
- **`--bench` and `--tour` use their own data folders** (`Pierr-bench`, `Pierr-tour`, through
  `PIERR_DATA`), never the real `%APPDATA%\Pierr`. The cache follows it too
  (`%LOCALAPPDATA%\<PIERR_DATA>\cache`): before 0.2.5 test torrents landed in the real cache.
  - Measuring stays off the network: no TV discovery.
  - Screenshots stall the UI while they encode: never take one inside a frame-time measurement.
- **Nothing listens on the network in tests.** Use `PIERR_LAN_HOST=127.0.0.1` and the fake TV
  (below). A program listening on the LAN makes Windows Firewall ask the user.
  - `torrent/TrackerScrape` asks a tracker at a loopback address from a socket bound to loopback,
    so `TrackerScrapeTest`'s fake UDP trackers (127.0.0.1) keep the scrape tests off the network.
- **The Windows and Android apps have the same features.** A feature added to one is added to the
  other (`SynrgStudio/pierr-android`, checked out next to this repo as `harbor-android`), in the way that suits each platform (the mini player here is
  picture-in-picture there; dropping a file here is "Open with" there).
- **`web/` is the project page's corpus** (facts, notes, pictures, `rules.md`): everything in it can be
  published. Update it, and its `CHANGELOG.md`, with each release.
- Code, comments and docs in English.
- Interface text comes only from `strings/`. `S.t(name)` and `S.p(name, count)` in QML;
  `Strings::get` in C++.

## Data (shared with the Compose version)

- **Data:** `%APPDATA%\Pierr`.
  - Holds `settings.json`, `progress.json`, `watchlist.json`, `watchlog.json`, `episodes.json` and `downloads.json`.
  - These are the same files as the Compose version (kotlinx JSON: unknown keys ignored, nulls left out, enums by name).
  - The first run of this version copies them to `before-0.2\`.
- **Cache:** `%LOCALAPPDATA%\Pierr\cache`, next to the installed program.
- **Checking compatibility:** `pierr.exe --check-data <folder>` reads every data file the way the
  app does and writes it back as `<name>.roundtrip.json`, with no window.
  - Run it on a **copy** of the real data and compare with the originals.
  - The only difference allowed is number formatting (`1.0` → `1`).

## How it fits together

### Layers

- **`src/`, by area:**
  - `core`: JSON, HTTP, files, text, coroutine helpers.
  - `data`: settings, progress, the list.
  - `tmdb`, `stremio`, `torrent`, `downloads`, `episodes`, `cast`.
  - `player`.
  - `platform`: Windows calls, the updater.
  - `app`: the `App` singleton that holds everything, and one model per screen.
- **`qml/`:**
  - `Main.qml` (the window) and `Shell.qml` (sidebar, one stack of screens per tab);
  - `screens/`, `player/`, `components/`;
  - `Theme` and `Nav` are singletons.
  - A row's ⋮ menu (Continue, Downloads) hangs below the row, and a `HoverHandler` only counts its
    own item's bounds: the menu has its own, and closes when the pointer is on neither (`closeMenu`).

### The seek bar's "loaded" marks

- mpv's `demuxer-cache-state` → `seekable-ranges`, plus, for a torrent, rqbit's
  `GET /torrents/{id}/haves` with `Accept: application/octet-stream`. That returns one bit per
  piece, the first piece in the high bit.
- rqbit gives no piece length. `torrent/PieceRanges` takes the power of two that makes
  `total_pieces`. Files run one after another, padding files included.
- `--bench` writes the marks as `player_loaded` and the shot as `player-loaded.png`.

### JSON

`core/Json` maps any `Q_GADGET` to and from JSON through its properties.

- Every gadget needs `bool operator==(const T&) const = default;` (moc compares MEMBER properties).
- Optional numbers are `QVariant`; optional strings are a null `QString`.
- An optional nested gadget is a `QVariant` property read through `Json::optional<T>`.
- Lists and maps of a gadget need `Json::registerGadget<T>()`: in `app/Registry.cpp`, or with
  `PIERR_REGISTER(...)` in its module.

### Coroutines (QCoro)

A task starts when it is called. The rules:

- Coroutine parameters are taken **by value**.
- Never keep a capturing coroutine lambda in a `std::function`. Call a free coroutine function
  from a plain lambda instead.
- After any `co_await`, check `QPointer` guards before touching a screen model or `this`.
- `Async::launch`, `mapLimited`, `orDefault`, `sleep` and `Mutex` cover the Kotlin patterns.

### QML pitfalls

- Don't use `model` as an id.
- Don't redeclare `enabled` or `top`.
- Wrap `visible:` bindings in `!!`.
- A TapHandler inside another one needs `gesturePolicy: TapHandler.ReleaseWithinBounds`.
- An empty `TapHandler {}` does not stop a click: it reaches what is behind too (a backdrop that
  closes the panel). To keep clicks from going through, use
  `TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds }`.
- `--tour` uses the mouse through Qt's real event path:
  - `Bench.move(x, y)` hovers, for what shows on hover;
  - `Bench.click(x, y)` clicks;
  - `Bench.center(objectName, within)` finds an item on screen.
- The Continue watching X and the row arrows are checked that way, but only when the tour's
  `progress.json` has entries.
- A property named `onX` is read as a signal handler.

### The video is in the scene

- `MpvItem` is a `QQuickFramebufferObject`: mpv's render API draws into its texture on Qt's render
  thread. That is why Qt runs on OpenGL (`setGraphicsApi(OpenGL)`).
- Resizing, maximizing and full screen redraw the video in the same frame as the controls, with
  no flash.
- mpv renders upright when the FBO is left unmirrored (no `setMirrorVertically`).

### Startup

- **libmpv is delay-loaded** (`/DELAYLOAD:libmpv-2.dll`): its 116 MB load when the player first opens.
- **`Native::warmUpGpu()` comes first in `main`.** It took the first frame from ~1.1 s to ~0.5 s.
  - When Qt creates the window it asks Direct3D 9 about the GPU. NVIDIA's loader then verifies
    the driver's signature, ~300 ms, every time the driver loads.
  - A Direct3D 9 object opened on a background thread, and never released, keeps the driver loaded.
  - The OpenGL driver is preloaded on a second thread.
- **The installer leaves out Qt Quick Controls and Dialogs.** They were 1,200+ files.
  - The folder and backup dialogs are Windows' own (`Native::choosePath`, on a thread of its own).
  - Don't import `QtQuick.Controls` or `QtQuick.Dialogs` in QML.

### mpv

- `hwdec=auto-safe` gives NVDEC on NVIDIA: zero-copy through CUDA, ~2 % of one core for 720p.
- CUDA's interop reserves ~290 MB of private bytes, but only ~65 MB more working set than
  `d3d11va-copy`.
- Resuming after a pause of 5 minutes or more runs `ao-reload` (`MpvItem::resumed`). After hours
  paused the video went on without sound, for minutes or until the player was reopened (Stremio
  and Harbor did it too). mpv's warnings from the audio output go to `pierr.log`.

### Images and HTTP

- Images are decoded at the size they are shown (`sourceSize` × `Screen.devicePixelRatio`).
- API answers are cached in `cache/api` (`core/Http`):
  - TMDB, 1 hour;
  - the addon catalogs, 3 hours;
  - addon manifests, 6 hours;
  - Wikidata, 7 days.

### Casting

"Play on a TV" sends to DLNA TVs and to Chromecasts (Google TV too), both found at once.

- `cast/Dlna` finds TVs by SSDP and drives them through UPnP AVTransport (SOAP).
- `cast/Chromecast` does without Google's library:
  - mDNS finds them: a `_googlecast._tcp` question with the "unicast answer" bit, so the answer
    comes back to the asking socket (nothing listens on 5353);
  - the Cast protocol drives them: JSON messages in a small protobuf envelope over TLS to port
    8009 (their certificate is their own: not verified). It opens Google's Default Media Receiver
    (`CC1AD845`) and loads the video from `LanServer`, with the subtitle as WebVTT. Matroska goes as
    `video/mp4`: the receiver plays it when it knows the codecs.
- `cast/LanServer` serves the video to the TV, under a random token per item, with byte ranges:
  - a local file;
  - the torrent stream (only on 127.0.0.1);
  - a link that needs headers;
  - the subtitle, converted to SRT.
- Checking it without a TV, on loopback only:
  ```powershell
  python scripts\fake-tv.py --loopback        # in another terminal
  $env:PIERR_LAN_HOST = '127.0.0.1'
  build\release\pierr.exe --check-cast <video file or http URL> http://127.0.0.1:49321/desc.xml
  ```
  - It prints the TV's state after play, pause, seek and stop (redirect stdout to a file to see it).
  - The fake TV prints each command and each fetch.
  - A Chromecast: `python scripts\fake-chromecast.py` (TLS on 127.0.0.1:48009, with a throwaway
    certificate from openssl, Git's if it isn't on PATH), then `--check-cast <video> cast://127.0.0.1:48009`.

### The window and Windows

- **Media controls** (`platform/MediaControls`, WinRT's SystemMediaTransportControls for the
  window): the keyboard's and headphones' media keys, and Windows' media flyout with the title and
  poster. The bench's silent player stays out of it. The flyout only lists windows on the visible
  desktop, so the hidden desktop can't check it.
- **One Pierr per data folder:** a second one hands its arguments (files, `magnet:` links) to the
  first through a `QLocalServer` named after the data folder, and quits.
- **Dropping on the window** (`app/Dropped`, `App::dropped`): a video or `.torrent`/magnet plays
  (with no title: no progress is kept), a subtitle joins what plays, a comic opens in the reader.
- **The mini player** (`P`): the same window, frameless and on top, 480×270 in a corner. The way
  back sets the geometry in one step after the frame is back (`App::placeWindow`): set piece by
  piece, Windows adjusts each against the frame and the window shrinks.
- **The notification area** (`Qt.labs.platform`'s SystemTrayIcon, no Qt Widgets): closing the
  window hides it (`closeToTray`); notifications are the icon's messages, so they need no
  AppUserModelID or shortcut. `startWithWindows` writes the Run key with `--tray`. The
  AppUserModelID (`SynrgStudio.Pierr`) is set at startup and on the installer's shortcuts.
- **Notifications:** finished downloads, new episodes (`EpisodeCalendar::refresh`, every 3 hours)
  and new chapters of the followed series (every 6 hours). None in `--bench` or `--tour`.
- **Handoff** (`stremio/Handoff`, `App::checkHandoff`): a pull that brings a position newer than ours
  marks it `elsewhere`; Home and a notification offer the newest from the last 24 h (checked at start
  and every minute, pulling only when `datastoreMeta` moved). Pushes send `lastWatched` = the entry's
  `updatedAt`, or our own plays would come back as "left elsewhere".
  - The source goes along (`SharedStream`, same format as Android's `SharedStream.kt`): Stremio drops
    unknown fields and refuses other collections, so each title gets a hidden library item
    `pierr-stream:<imdb>` (type "other", removed) with the source as JSON in its `name`. Local files
    aren't shared. A test reads what Android writes.
- **"Download on…"** (`stremio/Devices` has the format and the rules, `stremio/DeviceLink` the account
  side; same format as Android's `Devices.kt`, and `DevicesTest` reads what Android writes): hidden
  library items `pierr-device:<id>` (each install's card: name, platform, seen, accepts) and
  `pierr-send:<device id>:<progress key>` (a download for that device, written back with `done`).
  `StremioSync::doPull` hands every pull to `DeviceLink::onLibrary`; `App::checkHandoff` pulls every
  minute while signed in and handoff alerts or "Take downloads…" is on.
  - Testing it end to end writes to a real account: run a second copy with `PIERR_DATA` set (its own
    data folder and single-instance lock) and a copy of the signed-in settings. A test card left in
    the account: write it back with `accepts: false` and nobody lists it.
  - `--tour` shows the menu with made-up devices (`DetailScreen.devicesForTour`). The tour is always
    silent (`PIERR_SILENT`, set by `main.cpp`).
- **"Download the rest"** (Continue's menu; `AutoDownloads::downloadRest`, numbers in
  `downloads/PartialDownload`, the same as Android's): the video's beginning (32 MB or 1%: headers,
  fonts) and from 7% of the file before the position to the end. The middle stays a hole.
  - The file is sparse: rqbit's own already is, and the rest set `FSCTL_SET_SPARSE` (`openSparse`).
    Check with `fsutil sparse queryflag` and the size on disk.
  - Torrents: rqbit downloads the pieces a stream reads even for files not selected. So
    `TorrentEngine::openForPartialDownload` selects none (`update_only_files []`, refused while the
    torrent checks its data: retried), and four readers read the parts through the stream URL.
    Direct links: Range requests.
  - `fromMs` is where it is safe to play from: `PlayerController::seekTo` stops there, and a file that
    fails to open plays its source online (`playRestOnline`). mpv itself skips a hole ("Corrupt file
    detected. Trying to resync") and goes on at the next cluster.
  - Test without the internet: `rqbit share <video>` with `--listen-ip 127.0.0.1` and no DHT,
    trackers or LSD. Add a one-peer HTTP tracker answering 127.0.0.1 in the stream's `trackers`.
    Queue the items in `downloads.json` of a `PIERR_DATA` folder, with `downloadFolder` in a
    throwaway folder.
  - `--tour` shoots Continue's menu (`tour-continue-menu.png`) when two titles are in progress: the
    Home step before it removes the first one.

### The reader (comics and webtoons)

**Pierr brings no sources.** Everything online is added by hand by the user, and is optional: library
folders, servers, extension stores. The app and its pages never name a store or a site.

- **Local files** (`comics/`): `ComicArchive` reads CBZ, CBR (RAR 4 and 5), CB7, CBT and folders of
  images through libarchive. `ComicScan` turns the library folders into series:
  - a folder of books is a series;
  - a book on its own at the top of a library folder is a series of its own;
  - chapter numbers come from the names.
- **Catalog servers:** OPDS 1.2 (`Opds`, `OpdsModel`), as served by Komga, Kavita, Calibre-Web and
  Suwayomi:
  - folders, search and next pages;
  - books are read page by page (PSE) or downloaded whole;
  - sign-in is HTTP Basic, stored in `reader.json`, and pictures go through `image://comicremote`.
- **Suwayomi** runs the Mihon/Tachiyomi extensions:
  - reading goes through its OPDS (`<url>/api/opds/v1.2`). It opens on `explore` (the sources of
    its extensions): its root is its own library, empty unless things were added in Suwayomi;
  - the Read tab has it all in one place:
    - "Explore" (`SourcesPanel`) holds every Suwayomi's sources (`SourcesModel`, GraphQL `sources`,
      without the Local one), the OPDS catalogs, and one search across all the sources (four at a
      time, results showing as each answers);
    - the servers are on their own screen (`ServersScreen`), behind the header's button;
    - a Suwayomi opens on its own Explore (`SourcesScreen`);
  - the extensions screen opens on what the server knows (`extensions` query, fast); the stores are
    asked again (`fetchExtensions`, slow) on refresh, after adding one, or when nothing is known;
  - adult extensions are hidden unless asked for ("+18"), as in Mihon; installed ones always show;
  - a source failing is usually its site (Cloudflare's 522, an empty answer the extension can't
    read): the catalog says so in words ("source", "timeout", "offline", "server"), with the
    technical text small underneath, and counts the seconds while a slow one answers;
  - Suwayomi's picture cache fails now and then when many pictures are asked at once:
    `image://comicremote` asks again twice (not for a 404);
  - a chapter that is no longer there (file gone, or 404/410 from the server) leaves "Continue
    reading" (dismissed, progress kept); so does everything read from a server that's removed;
  - a source's OPDS search only searches the library, so searching a source uses GraphQL
    `fetchSourceManga` (`Suwayomi::searchSource`), as `suwayomi-search:/<source>/<page>?q=` feeds;
  - Suwayomi keeps each store under its own address (`index.pb`, `repo.json`), and
    `removeExtensionStore` matches that one: remove by the `indexUrl` it returns;
  - stores and extensions go through GraphQL (`Suwayomi`, `ExtensionsModel`);
  - the store field takes what people paste (`ExtensionStores`): several at once, a store's GitHub
    page, `tachiyomi://add-repo` links, repo.json or index.pb. All of it becomes the
    `index.min.json` Suwayomi wants;
  - a store offers thousands of extensions: the screen shows 200, and a filter by name or by
    language code finds the rest;
  - its chapters link to an entry of their own (`type=entry`), fetched when opened;
  - Pierr asks for pages with `updateProgress=false`, since it fetches ahead and keeps its own progress.
- **Suwayomi on this computer** (`SuwayomiEngine`) is opt-in:
  - it downloads the pinned server jar and a Zulu JRE (~240 MB, both checked by sha256) into
    `%LOCALAPPDATA%\Pierr\suwayomi`;
  - before each start it writes `server.conf` with `127.0.0.1` only (no firewall question), no web
    UI, no tray icon and no browser tab;
  - it runs `javaw` in Pierr's job object, on a port kept between starts (saved chapters keep their
    addresses);
  - if one already answers on its port (left from before, or another Pierr window), it is used and
    put in Pierr's job object (`Native::processListeningOn`): a second one can't open the database;
  - it gets its own `java.io.tmpdir` (`suwayomi\tmp`): its picture cache lives there, and two
    sharing `%TEMP%\Tachidesk` lose pictures;
  - a failed start shows the last error in `data\logs\application.log`;
  - on its first start Suwayomi itself downloads KCEF, a built-in Chromium for the extensions
    that need a browser (~560 MB in `data\bin\kcef`). The install dialog says so.
- **The reader** (`ReaderModel`, `qml/reader/Reader.qml`):
  - pages become files in the cache (`cache/comics/pages`, 2 GB, oldest first), each one showing as
    it lands;
  - `image://comicpage` decodes a page once at the width shown and cuts it into 4096-pixel slices: a
    webtoon strip is never one texture taller than the GPU takes;
  - in long-strip mode only pages near the screen hold pictures;
  - the mode is chosen from the pages' shape (taller than 2:1 reads top to bottom) and ComicInfo's
    `Manga`, and can be set per series.
- **Following a series** (a server's chapter feed): `ChapterUpdates` lists its chapters (a
  Suwayomi series is asked to fetch them from its source first) and `ReadingRepository::updateChapters`
  counts the new ones; the first look only takes note. The Read screen shows them with a badge.
- **AniList** (`Tracking`): a series is matched by hand; a finished chapter moves the entry's
  progress up, and opening the series marks the chapters up to it as read. Chapter numbers come
  from `ComicScan::numberIn`. Signing in uses AniList's PIN page (the user pastes the token), with
  Pierr's API client id in `Tracking.cpp` (`kClientId`); while it is empty, the settings say AniList
  isn't available. The client is made at anilist.co/settings/developer with the redirect URL
  `https://anilist.co/api/v2/oauth/pin`.
- **Checking it without real servers:**
  ```powershell
  python scripts\fake-opds.py <comics folder>   # OPDS on 127.0.0.1:49400, demo / demo; /opds/slow, /opds/error/<status>
  $env:PIERR_DATA = 'Pierr-tour'; build\release\pierr.exe --check-suwayomi <series folder>
  ```
  - `--check-suwayomi <series folder> [stores]` installs Suwayomi into that data folder's copy
    (the download is big), starts it, copies the series into its Local source, and walks GraphQL,
    OPDS and a page. [stores] are added, counted and taken out again, with nothing installed. It
    prints each step, with no window.
  - `--tour` covers the reader too when the tour's `reader.json` has a library folder, a server
    with the id `fake` (the fake OPDS), and the `local` Suwayomi.
- `strings/*/strings_reader.xml` and `strings_desktop.xml` are Pierr's own (`sync-strings.ps1` leaves
  them). Android text worded for the phone is left out by name in the script and has its own
  version in `strings_desktop.xml`.

### Installer and updates

- `installer/Pierr.wxs` is built with WiX 5, a dotnet tool installed in `C:\Qt\buildtools\wix` on first use.
  - It installs per user into `%LOCALAPPDATA%\Pierr`, with Start menu and desktop shortcuts and no questions.
  - It uses the Compose version's UpgradeCode, so it replaces that version.
  - It ends any `pierr.exe` still running first (`util:CloseApplication`, WiX's Util extension, which
    `package.ps1` adds on first use). A close message wouldn't do: with "close to the notification area" on,
    it only hides the window. Stores are written with `QSaveFile`, so ending it leaves no half-written file.
  - Pierr opens when the install is done: with `LAUNCHAPP=1` (the updater passes it), or with any UI
    (`UILevel > 2`, a double-click); not with `/qn`.
  - **`pierr.exe` must carry a version** (`resources/pierr.rc`, from the CMake version). Windows
    Installer never replaces a file that has a version with one that has none, so an upgrade from
    the Compose version removed its `Pierr.exe` and installed nothing in its place.
  - `REINSTALLMODE=amus` copies every file whatever its version, so a rebuild of the same version
    reinstalls over the last one.
- The staging folder is gathered fresh by windeployqt, with the Visual C++ runtime DLLs beside the
  program. Nothing comes from leftovers in `build\release`.
- `wix msi validate` reports ICE38 for every file. Per-user installs keyed by file always get it.
- Releases: `.\scripts\release.ps1 -NotesFile notes.md` uploads `Pierr-<version>.msi` to a GitHub
  release of `SynrgStudio/pierr-android` (tag `windows-v<version>`) and tags this repo
  (`SynrgStudio/pierr-windows`) `v<version>`.
  - **Never mark a Windows release "latest"** (the script passes `--latest=false`): the Android
    app's updater and the project page's download button read `releases/latest`.
  - `platform/Updater` finds the newest one among the last 20 releases and checks its sha256
    (GitHub's asset digest).
  - It then runs `msiexec /i … /passive` and quits.
  - **Quit with `win.quitApp()`, never a bare `Qt.quit()`.** In Qt 6 a quit first closes the windows, and
    with "close to the notification area" on the window only hides. The updaters of 0.2.5 and 0.3.0 do
    that: the old version stayed running and took over the new one when it opened. Since 0.3.0.1 the
    installer ends it, whatever version asked for the update.
- The installer carries `LICENSE.txt` and `installer/NOTICE.txt` (the source's address and each
  bundled component's license). shinchiro's libmpv is a GPL build, so every installer published
  needs its source published too. Update the notice when a dependency changes.

## Measurements (RTX 3090, hidden desktop, 2026-11-28)

| | Compose version | This version |
|---|---|---|
| First frame | 1.9 s | 0.42–0.5 s (0.7 s with the CPU busy) |
| Video first frame after click | 1.3 s | 0.95–1.3 s |
| Memory, home (working set) | ~335 MB | ~230 MB |
| Full screen: first frame at the new size | several windows, flashes | 66–100 ms, video included |
| Scrolling the home screen | — | 60 fps, no frame over 20 ms |
| Installer | — | 57 MB, 63 files |
