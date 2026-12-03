---
title: The reader (comics and webtoons)
status: stable
updated: 2026-12-02
---

Pictures: `read.jpg`, `reader-catalog.jpg`, `reader-strip.jpg`, `reader-two-pages.jpg`. The pages in them are
generated placeholders, not real comics.

**Pierr brings no sources** (`bundled_reader_sources`). Everything it reads is added by hand by the user: library
folders on the computer and catalog servers the user runs or uses. The app and its pages never name or link a
store, a site or a source of comics.

## Local files

- **Formats:** CBZ, CBR (RAR 4 and 5), CB7, CBT, and folders of images, read through libarchive (built from
  pinned sources into the program, with zlib and liblzma).
- **Library folders** ("Add folder") are only read: nothing in them is moved, renamed or changed.
  - A folder of books is a series; a book alone at the top of a library folder is a series of its own.
  - Chapter numbers come from the file names, sorted the way people number things (2 before 10).
- **Dropping** a comic file on the window opens it in the reader.

## Catalog servers (OPDS)

- Any **OPDS 1.2** catalog the user adds ("Add server"): the kind of server people run for their own collection
  (Komga, Kavita and Calibre-Web serve one). Sign-in is HTTP Basic; the user name and password are kept in the
  reader's data file on the computer.
- Folders, next pages and search inside a catalog.
- Books are read **page by page** when the server streams pages (OPDS-PSE), or **downloaded whole** and then read
  like a local file.
- **Following a series** of a catalog: its chapters are checked every `chapter_check_hours` hours while Pierr
  runs; the first look only takes note, later ones count new chapters, which show with a badge in the Read tab
  and, if enabled, as a Windows notification.
- A failing server says so in words (a timeout, the server offline, a server error), with the technical text
  small underneath, and counts the seconds while a slow one answers.

## The Read tab

Continue reading (with the page reached), Following, the Library of local series, the catalog servers
("Explore"), and the library folders.

## Reading

- **Modes:** long strip (top to bottom, for webtoons), pages, manga (right to left) and two pages side by side.
  **Automatic** picks long strip when the pages are much taller than wide (taller than 2:1) and manga when the
  book's ComicInfo says so; the mode chosen by hand is kept per series.
- **Turning pages:** a click on the right or left side, the mouse wheel, the arrows on screen, the keyboard, and
  a page bar.
- **Pages from servers** become files in a cache (`reader_page_cache_gb` GiB, oldest first), each showing as it
  lands, and the next ones are fetched ahead.
- **Long strips:** a page is decoded once at the width shown and cut into slices `reader_slice_px` px high, so a
  webtoon strip is never one texture taller than the GPU accepts; only pages near the screen hold pictures.
- **Progress** is kept per book (page and position in the strip) and shown in Continue reading.

## Not in 0.2.4

- **AniList:** the settings have an AniList section, but 0.2.4 has no AniList client id, so it says AniList
  isn't available. Don't announce AniList sync.
- The reader is not part of the Stremio sync or of the backup file: reading progress, servers and library folders
  stay on that computer.
