---
title: Installing and updating
status: stable
updated: 2026-12-03
---

## Installing

- Download `Pierr-0.3.0.msi` (`[project].download`, `installer_mb` MB) and run it. Windows 10 or 11, 64-bit.
- The Windows installers are published in the releases of the Android app's repository
  (`SynrgStudio/pierr-android`, tags `windows-v<version>`), next to the Android APKs. They are never marked
  "latest": the Android app's updater and the page's Android download button read `releases/latest`.
- **Per user, no admin prompt:** it installs into `%LOCALAPPDATA%\Pierr` with a Start menu and a desktop shortcut,
  and asks no questions (no license or folder pages).
- **Unsigned:** the installer has no code-signing certificate, so Windows SmartScreen may warn before it runs
  ("More info" → "Run anyway"). The SHA-256 of each installer is in the release notes and in GitHub's asset
  digest (`[project].installer_sha256` for 0.3.0), so a download can be checked before running it:
  `Get-FileHash Pierr-0.3.0.msi`.
- Built with WiX 5. It carries the program, Qt, libmpv, rqbit, the Visual C++ runtime, `LICENSE.txt` and
  `NOTICE.txt` (each bundled component's license and where its source is).

## Where things go

- Program and caches: `%LOCALAPPDATA%\Pierr` (the cache in `cache\` next to the program: API answers, images,
  torrent data, comic pages).
- Data: `%APPDATA%\Pierr`: settings, progress, the list, watched history, the episode calendar, downloads and the
  reader's state, as small JSON files.
- Downloads: `Videos\Pierr` unless another folder is chosen in Settings.

## Updating from inside the app

1. When the app opens (and from Settings → Updates → Check now) it asks GitHub for the last
   `update_releases_scanned` releases of the Android repository and takes the newest `Pierr-<version>.msi` among
   them. Versions are compared on all four numbers.
2. If it is newer than the running version, a card on Home offers it ("Not now" hides that version).
3. "Update" downloads it with progress while computing its SHA-256, and compares it with the digest GitHub
   publishes for that asset. A file that doesn't match is deleted and never run.
4. Pierr starts `msiexec /i … /passive` on it and closes; the installer replaces the old version in place and
   opens the new one. Progress, lists, settings and downloads stay.

The check on opening can be turned off in Settings. It talks only to GitHub's API and its download servers.

## Uninstalling

From Windows' "Installed apps", like any MSI. The data folder in `%APPDATA%\Pierr` is the user's and stays.
