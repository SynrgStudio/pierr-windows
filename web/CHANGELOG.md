# Changes to Pierr for Windows' corpus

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
