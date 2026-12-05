# What is never published about Pierr for Windows

These rules come before everything else in this corpus.

1. **No content sources by name.** Never name, link, recommend or show any third-party stream addon, torrent site,
   tracker, release group or debrid service, and never show a torrent or release name in a picture. Say "your
   addons" or "the addons on your Stremio account". The only addons that can be named are OpenSubtitles v3 (the
   app adds it), Cinemeta (Stremio's metadata addon) and the TMDB addon.
   *Why: Pierr is a client. Naming sources reads as recommending them, and that is not what the app is.*

2. **The reader brings no sources.** Never name or link a comic store, site, scanlation group, extension,
   extension store or source, and never show one in a picture. The reader reads the user's own files and the
   catalog servers the user adds. Server software the user runs may be named as such (Komga, Kavita, Calibre-Web,
   as the app's own "Add server" dialog does). Suwayomi and its extensions stay out of the page until
   `notes/reader-suwayomi.md` is `stable`.
   *Why: the same as rule 1, and the reader is the part most easily read as a piracy tool.*

3. **Never promise content.** No "free movies", "watch anything", "every movie and show", "read any manga" or
   similar. The app shows metadata and plays what the user's own addons return; say so plainly where it fits, and
   say that it ships no stream addons and no comic sources.
   *Why: it is true, and it is the line between a player and a piracy tool.*

4. **Not Stremio.** It is an independent app that "works with your Stremio account". Don't use Stremio's logo and
   don't imply Stremio made, endorses or supports it.
   *Why: it didn't.*

5. **Only the name Pierr.** The earlier Windows version is "the earlier Compose Desktop version" (0.1.x, never
   released publicly); don't give it another name, and don't compare Pierr with, or link it to, other projects or
   apps. Nothing about other projects' history or status.
   *Why: it isn't ours to tell, and it isn't about this app.*

6. **Only measured numbers.** Every number on the page is a `fact`. The measurements are from 2026-11-28, on one
   machine with an RTX 3090, before 0.2.4 was published: say so next to them, don't present them as any computer's
   numbers, and don't turn the range into a single best case. No "starts in N ms on your PC", "N× faster than X"
   or comparisons with other apps: only the earlier Compose version was measured. Numbers in `notes/` that
   describe behavior (a 10 s skip, a 3-hour check, a 12 GiB cache) come from the source and can be used as written
   there.
   *Why: the facts are what make the page trustworthy.*

7. **Credits that must appear with the pictures.**
   - Pictures with Tears of Steel (`player*.jpg` except `player-no-peers.jpg`, `streams.jpg`,
     `title-open-movie.jpg`, `continue.jpg`, `home.jpg`, `home-handoff.jpg`, `continue-menu.jpg`,
     `streams-download-on.jpg`): "Tears of Steel
     (CC BY 3.0) Blender Foundation | mango.blender.org".
   - Pictures with Sintel (`continue.jpg`, `home.jpg`, `spanish-home.jpg`, `home-handoff.jpg`,
     `continue-menu.jpg`, `downloads-rest.jpg`, `streams-live-seeds.jpg`, `player-no-peers.jpg`): "Sintel (CC BY
     3.0) Blender Foundation | durian.blender.org".
   - Posters, artwork and metadata come from TMDB: the page carries "This product uses the TMDB API but is not
     endorsed or certified by TMDB."
   - "Open Movies", the addon in the pictures, was made only to take them; it is not part of Pierr and must not be
     presented as one of its features or as an addon to install. The same goes for "Fake library" and the "Demo"
     comics in the reader pictures: a pretend server and generated pages, not content Pierr offers.
   - "Where to watch" data is JustWatch's, through TMDB: wherever the page shows or describes it, it says so.
   *Why: licenses and honesty about the pictures.*

8. **Only what 0.4.0.1 has.** Nothing that isn't in a published release is announced or shown. In particular:
   AniList sync (the section exists but 0.4.0.1 can't connect), the reader on Android, a signed installer, a Store
   listing, ARM or 32-bit builds.
   *Why: someone who installs the app from the page must find what the page shows.*

9. **No personal data.** No account emails, device or TV names, IP addresses other than 127.0.0.1, user names or
   disk paths of a real machine. Generic install locations (`%LOCALAPPDATA%\Pierr`, `%APPDATA%\Pierr`) are fine.
   The pictures were taken with no Stremio account signed in, in the tour's own data folder (the two of 0.4.0's
   "Download on" with a placeholder session, you@example.com, and made-up device names); pictures that showed
   a folder path (the Read tab's folder list, a series' folder, the download folder in Settings) were left out.
   *Why: privacy.*

10. **Unsigned, not on a store.** Say plainly that the installer isn't signed and SmartScreen may warn, with the
    SHA-256 to check it. Don't say or suggest it is on the Microsoft Store, winget or any other store, and don't
    use store badges. The download is the MSI on GitHub Releases.
    *Why: it is true, and hiding the warning would make it look like something is wrong.*

11. **The download link is the Windows one.** The Windows installers are published in the Android repository's
    releases and are never "latest": link the Windows MSI or its release page (`[project].download`,
    `[project].release_page`), never `releases/latest`, which is the Android APK.
    *Why: `releases/latest` would hand a Windows user an APK.*
