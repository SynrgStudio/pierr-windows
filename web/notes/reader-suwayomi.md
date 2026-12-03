---
title: The reader and Suwayomi
status: draft
updated: 2026-12-02
---

Draft: this is in 0.2.4, but whether and how the page mentions it is not decided. Suwayomi runs Mihon/Tachiyomi
extensions, which read sites; describing it closely gets near naming sources. Until this note is `stable`, the
page says only "OPDS catalog servers you add yourself" (`reader.md`). No pictures of it are in `media/`.

## What 0.2.4 does with it

- **A Suwayomi server the user runs** can be added like any catalog server. Pierr reads it through its OPDS feed
  and its GraphQL API: the sources of its extensions in one "Explore" place, a search across all of them (four at
  a time, results showing as each answers), and its extensions screen.
- **Suwayomi on this computer** is opt-in, from "Add server":
  - Pierr downloads a pinned Suwayomi server and a Java runtime (about 240 MB together, both checked by SHA-256)
    into its own folder, and on first start Suwayomi itself downloads a built-in Chromium some extensions need
    (about 560 MB). The dialog says so before installing.
  - It is configured to listen on `127.0.0.1` only (no Windows Firewall question), with no web UI, tray icon or
    browser tab, and runs inside Pierr's job object, so it stops with Pierr.
- **Extension stores:** the user pastes a store's address; Pierr installs nothing by itself and comes with no
  store. Adult extensions are hidden unless asked for.
- Pierr asks Suwayomi for pages without marking progress there, since it fetches ahead and keeps its own.

## Never on the page

- The name, address or repository of any extension store, extension or site, and any picture of an extension
  list or a source's catalog.
