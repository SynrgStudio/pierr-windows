---
title: The player
status: stable
updated: 2026-12-02
---

Pictures: `player.jpg`, `player-controls.jpg`, `player-tracks.jpg`, `player-sound.jpg`,
`player-second-subtitle.jpg`, `settings.jpg` (subtitle style), `home-handoff.jpg` (the "Pick up where you left off"
card).

## mpv inside the window

- The video is **libmpv** (mpv's library), drawn through mpv's render API into an OpenGL texture that is part of
  the Qt Quick scene (`MpvItem`, a `QQuickFramebufferObject`). The controls are QML drawn in the same scene, not a
  second window over the video.
- So resizing, maximizing and full screen redraw the video in the same frame as the controls, with no flash:
  `fullscreen_frame_ms_min`–`fullscreen_frame_ms_max` ms to the first frame at the new size.
- **Formats:** whatever mpv plays (MKV, MP4, WebM, MOV, AVI, TS, HLS…), from a direct link, a downloaded file or
  the local torrent stream. Audio formats included (DTS, TrueHD…): FFmpeg is inside libmpv.
- **Hardware decoding:** `hwdec=auto-safe`. On NVIDIA that is NVDEC, zero-copy through CUDA: about
  `nvdec_cpu_pct`% of one core for 720p.
- Addon request headers (`proxyHeaders`) are sent with the stream when an addon asks for them.
- libmpv (`libmpv_mib` MiB) is delay-loaded: it is read from disk when the player first opens, not at startup.

## Mouse and keyboard

- A click pauses or plays; a double click toggles full screen. Moving the mouse shows the controls; they hide
  after a few seconds while playing.
- **Keys:** Space or K play/pause; ← → (or J, L) `skip_s` s back or forward; ↑ ↓ volume; M mute; F or F11 full
  screen; P mini player; N next episode; S skip the intro when offered; Esc closes the open panel, then leaves the
  mini player or full screen, then closes the player.
- **Media keys and Windows' media controls:** the keyboard's and headphones' play/pause keys work, and Windows'
  media flyout shows the title and poster with its buttons (WinRT's SystemMediaTransportControls for the window).

## Tracks, subtitles and speed

A side panel (it doesn't cover the whole picture) for audio, subtitles and speed:

- **Subtitles from the file and online:** online ones come from the subtitle addons on the account
  (OpenSubtitles v3 is added by default), listed by language and numbered ("English 1", "English 2"…) when a
  language has several.
- **Automatic:** with a preferred subtitle language set, the first online subtitle in it turns on by itself
  unless the file has that language or the user already picked something.
- **Remembered per title:** the audio language and the exact subtitle chosen are kept for that movie or series;
  the next episode uses the same choice when it has it.
- **Sync:** −0.5 s, −0.1 s, +0.1 s and +0.5 s, kept for that video.
- **Size and style** (Settings → Playback, with a live preview): Small to Huge; white, yellow or light blue; an
  outline, a shadow or a dark box; normal, bold or serif; low, normal or higher on screen.
- **From a file:** dropping a subtitle file (SRT, ASS/SSA, VTT, SUB, SUP/IDX) on the window adds it to what is
  playing.
- **Speed:** 0.75×, normal, 1.25×, 1.5× and 2×.

## Second subtitle

A second subtitle, in another language, shown at the top of the picture: for learning a language, or for
watching with someone who reads another one. It comes from the subtitle addons and uses mpv's own secondary
subtitle track, so it follows the same sync.

## Sound

In the sound panel, kept for every video, as FFmpeg audio filters inside mpv:

- **Night mode:** a compressor brings loud scenes down and quiet ones up.
- **Clearer dialogue:** an equalizer lifts the voice range (around 2.5 kHz) and lowers the rumble around 150 Hz.
- **Volume boost:** 150% or 200% (`volume_boost_max_pct`), louder than Windows' maximum.
- A limiter at the end of the chain keeps a boosted or compressed sound from clipping.
- **After a long pause:** resuming after `audio_reopen_pause_min` minutes or more paused reopens the audio output.
  Before 0.3.0, after hours paused the video could go on without sound until the player was opened again (other
  mpv-based players do the same).

## Skip intro

Learned from the user: a jump forward of `intro_jump_min_s` s to `intro_jump_max_s` s in the first
`intro_learn_window_min` minutes of an episode is taken as skipping the intro. From then on the series' episodes
offer **Skip intro · 1:25** around the time it usually starts, and jump that same length. Nothing is looked up
anywhere: no intro database, no audio analysis.

## Next episode

- About `next_episode_prefetch_min` minutes before the end of an episode, the player looks up the next one's
  stream, preferring the same release (Stremio's `bingeGroup`), then the same addon and quality, then the same
  addon. If it is a torrent, the engine starts fetching it then, so the next episode begins at once.
- At the end a card with the next episode appears with a `autoplay_countdown_s`-second countdown.
  "Autoplay next episode" can be turned off in Settings.

## Sleep timer

15, 30 or 45 minutes, 1 hour, 1 h 30, or at the end of the episode or movie. It fades the volume out, then
pauses.

## Mini player

`P` or its button turns the same window into a frameless, always-on-top `mini_player_width_px`×270 window in a
corner of the screen; the same key brings back the window as it was (size, position, maximized). It is the
Windows counterpart of Android's picture-in-picture.

## Resume

Progress is saved while playing and when the player closes; a video counts as watched at `finished_pct`%.
Resuming from Continue goes back into the player with the same stream and position. With a Stremio account the
progress also goes to the account.

While mpv waits for the video, after opening it or after a seek (for example to a part of a torrent that isn't
downloaded yet), the player shows a loading indicator.

## Keep watching on another device

Since 0.2.5, something stopped on another device signed in to the same Stremio account (Pierr for Android, or
Stremio) can be picked up on the PC, and the other way around. There is no server of Pierr's own: it is the
account's library records.

- **On the PC:** when Pierr finds a newer position for a title from elsewhere, Home shows a card ("Pick up where
  you left off", with Keep watching and Not now), for `handoff_window_hours` hours, and Windows shows a
  notification. Pierr checks every `handoff_check_min` minutes while it runs, in the window or the notification
  area, and only downloads the library when the account says something changed. The notification can be turned
  off in Settings.
- **Sending:** a devices button in the player pauses and writes the position at once, so it is on the account
  before the other device looks. Closing the player the usual way also writes it.
- **The stream travels too:** Stremio's records drop fields they don't know, so the stream (a torrent or a link,
  with its addon's name and title) goes in a separate hidden record of the same library, which Stremio doesn't
  show. The other device continues from the same stream without asking; Pierr for Android reads and writes the
  same record. Files from the PC's disk are not shared.

## Download on another device

Pictures: `streams-download-on.jpg`, `settings-devices.jpg`.

Since 0.4.0, a stream can be downloaded on another device signed in to the same account (a phone with Pierr for
Android 0.14.0, or another computer with Pierr for Windows 0.4.0), from the PC and the other way around. Like Keep
watching, there is no server of Pierr's own: the request is a hidden record in the account's library.

- **Choosing:** signed in, a stream's download button opens a menu: "Download on" this computer, or one of the
  others by name (a phone or computer icon). With no other devices yet, the menu has this computer and a note on how
  they show up (since 0.4.0.1; in 0.4.0 the button then downloaded here without asking). Signed out, it downloads
  here.
- **Arriving on the PC:** Pierr starts it on its next look at the account (every `handoff_check_min` minutes while
  it runs, in the window or the notification area) and shows a Windows notification with what came in and from
  which device. With Pierr closed, it starts the next time Pierr opens. A request older than `send_window_days`
  days is not started.
- **Arriving on a phone:** within a minute with Pierr open there, or at its background check (about every 15
  minutes); with Pierr closed, Android only lets it start from a notification the user taps.
- **The devices:** each install writes a card in the account (a name, phone or computer, and when it was last
  seen), at most once a day or when its name or switch changes. Devices not seen for `device_shown_days` days drop
  out of the menu. The PC's name is the computer's own until changed in Settings → Stremio account, where **Take
  downloads from your other devices** (on by default) also takes it out of the others' menus.
- **What travels:** the title, the episode and the stream (a torrent or a link), not files from the PC's disk. The
  download goes to the receiving device's own folder, with its own settings.
