// --tour: walks through the screens and saves a screenshot of each (tour-*.png in the data folder),
// to check the interface without anyone at the screen. Run it on the hidden desktop:
//   scripts\hidden-desktop.ps1 -Program build\release\pierr.exe -Arguments '--tour'
function start(win, Nav, Bench, timer) {
    const steps = []
    const wait = ms => steps.push({ wait: ms })
    const until = (check, name) => steps.push({ until: check, name: name })
    const run = fn => steps.push({ run: fn })
    const shot = name => run(() => Bench.capture("tour-" + name + ".png"))

    until(() => Nav.home && Nav.home.postersReady >= 6, "home")
    wait(1500)
    shot("home")
    // The X on a Continue watching card: it shows on hover and takes the card off, without opening it.
    let at = null
    run(() => { at = Bench.center("continueRemove"); if (at.x >= 0) Bench.move(at.x, at.y) })
    wait(500)
    shot("home-continue-hover")
    run(() => { if (at.x >= 0) Bench.click(at.x, at.y) })
    wait(1000)
    shot("home-continue-removed")
    run(() => Nav.select("search"))
    wait(4000)
    shot("search")
    run(() => Nav.select("home"))
    // A movie (Fight Club), its page scrolled, and its sources.
    run(() => Nav.push("Detail", { mediaType: "Movie", tmdbId: 550 }))
    wait(5000)
    shot("detail-movie")
    run(() => Nav.shell.topScreen().scrollTo(700))
    wait(2500)
    shot("detail-movie-below")
    // The cast row's arrow: it pages the row, without opening the person under it.
    run(() => { at = Bench.center("rowArrowRight", Nav.shell.topScreen()); if (at.x >= 0) Bench.move(at.x, at.y) })
    wait(500)
    shot("detail-cast-hover")
    run(() => { if (at.x >= 0) Bench.click(at.x, at.y) })
    wait(1200)
    shot("detail-cast-paged")
    // Its sources, while the addons are still answering (the loading spinners).
    run(() => Nav.shell.topScreen().chooseSource())
    wait(700)
    shot("streams-loading")
    wait(6000)
    shot("streams")
    // The "1080p" filter, clicked with the mouse: the panel must stay open.
    run(() => Bench.click(win.width - 620 + 177, 109))
    wait(800)
    shot("streams-1080p")
    // A source's download button with other devices on the account: "Download on…". A click
    // anywhere else closes the menu.
    run(() => Nav.shell.topScreen().devicesForTour([
        { id: "a", name: "Pixel 8", platform: "android", computer: false },
        { id: "b", name: "Living room PC", platform: "windows", computer: true },
    ]))
    wait(400)
    run(() => { at = Bench.center("streamDownload", Nav.shell.topScreen()); if (at.x >= 0) Bench.click(at.x, at.y) })
    wait(700)
    shot("streams-download-on")
    // Signed in with no other devices yet: it still asks, and says how they show up.
    run(() => Bench.click(win.width - 60, 109))
    run(() => Nav.shell.topScreen().devicesForTour([]))
    wait(400)
    run(() => { at = Bench.center("streamDownload", Nav.shell.topScreen()); if (at.x >= 0) Bench.click(at.x, at.y) })
    wait(700)
    shot("streams-download-on-none")
    // An empty spot of the panel (right of the filters; lower down there may be sources, and a
    // click there plays one): it closes the menu and the panel stays open.
    run(() => Bench.click(win.width - 60, 109))
    wait(800)
    shot("streams-empty-click")
    run(() => Nav.back())
    // A series (Breaking Bad) with its episodes.
    run(() => Nav.push("Detail", { mediaType: "Tv", tmdbId: 1396 }))
    wait(5000)
    shot("detail-series")
    run(() => Nav.shell.topScreen().scrollTo(600))
    wait(2500)
    shot("detail-series-episodes")
    run(() => Nav.back())
    // A person without a TMDB key: the addon's search and Wikidata.
    run(() => Nav.push("Person", { name: "Brad Pitt", titleImdb: "tt0137523" }))
    wait(9000)
    shot("person")
    run(() => Nav.select("continue"))
    wait(2500)
    shot("continue")
    // A row's menu: "Download the rest" shows while it isn't downloaded.
    run(() => { at = Bench.center("continueMore"); if (at.x >= 0) Bench.click(at.x, at.y) })
    wait(600)
    shot("continue-menu")
    run(() => { if (at.x >= 0) Bench.click(at.x, at.y) })
    run(() => Nav.select("library"))
    wait(1500)
    shot("library")
    run(() => Nav.push("Stats", {}))
    wait(1500)
    shot("stats")
    run(() => Nav.back())
    run(() => Nav.push("Downloads", {}))
    wait(1500)
    shot("downloads")
    run(() => Nav.select("settings"))
    wait(1500)
    shot("settings")
    run(() => Nav.shell.topScreen().scrollTo(900))
    wait(800)
    shot("settings-below")
    // The reader, when the tour's data has a library folder (reader.json): the library, a series,
    // a long strip, pages with a spread, two pages, and manga right to left.
    const seriesKey = title => { const s = App.comics.series.find(x => x.title === title); return s ? s.key : "" }
    const readSeries = (title, index) => run(() => { if (win.readerItem) win.readerItem.close(); const k = seriesKey(title); if (k) Nav.read(App.comics.readRequest(k, index)) })
    run(() => Nav.select("read"))
    wait(3000)
    shot("read")
    run(() => Nav.shell.topScreen().showServerDialogForTour("local"))
    wait(600)
    shot("read-add-server")
    run(() => Nav.shell.topScreen().closeServerDialogForTour())
    run(() => { const k = seriesKey("Demo Webtoon"); if (k) Nav.push("Series", { seriesKey: k }) })
    wait(1500)
    shot("read-series")
    readSeries("Demo Webtoon", 0)
    wait(3000)
    shot("reader-strip")
    run(() => { if (win.readerItem) win.readerItem.goToPage(2) })
    wait(1500)
    shot("reader-strip-page3")
    readSeries("Demo Comic", 0)
    wait(2500)
    shot("reader-pages")
    // Pages turn with the mouse: a click on the right side, a turn of the wheel, the arrow below.
    run(() => Bench.click(win.width * 0.85, win.height * 0.5))
    wait(900)
    run(() => Bench.mark("reader_after_click", win.readerItem ? win.readerItem.pageForTour() : -1))
    run(() => Bench.wheel(win.width * 0.5, win.height * 0.5, -1))
    wait(900)
    run(() => Bench.mark("reader_after_wheel", win.readerItem ? win.readerItem.pageForTour() : -1))
    run(() => { Bench.move(win.width * 0.5, win.height - 30); })
    wait(400)
    run(() => { const at = Bench.center("readerNext"); if (at.x >= 0) Bench.click(at.x, at.y) })
    wait(900)
    run(() => Bench.mark("reader_after_arrow", win.readerItem ? win.readerItem.pageForTour() : -1))
    shot("reader-pages-turned")
    run(() => { if (win.readerItem) win.readerItem.goToPage(0) })
    run(() => { if (win.readerItem) win.readerItem.goToPage(3) })
    wait(1500)
    shot("reader-spread")
    run(() => { if (win.readerItem) win.readerItem.setModeForTour("double") })
    wait(1500)
    shot("reader-double")
    run(() => { if (win.readerItem) win.readerItem.setModeForTour("auto") })
    readSeries("Demo Manga", 0)
    wait(2500)
    shot("reader-manga")
    run(() => { if (win.readerItem) win.readerItem.close() })
    run(() => Nav.back())
    wait(1500)
    shot("read-continue")
    run(() => Nav.shell.topScreen().scrollTo(5000))
    wait(2500)
    shot("read-explore")
    run(() => Nav.push("Servers", {}))
    wait(1200)
    shot("read-servers")
    run(() => Nav.back())
    // A catalog server, when the tour's data has one with the id "fake" (scripts\fake-opds.py): its
    // root, a page of series, a series' books, a book read as a page stream and one downloaded.
    const hasFake = () => App.reading.servers.some(s => s.id === "fake")
    run(() => { if (hasFake()) Nav.push("Opds", { serverId: "fake" }) })
    wait(2000)
    shot("opds-root")
    run(() => { if (hasFake()) Nav.push("Opds", { serverId: "fake", url: "http://127.0.0.1:49400/opds/series" }) })
    wait(2000)
    shot("opds-series")
    run(() => { if (hasFake()) Nav.push("Opds", { serverId: "fake", url: "http://127.0.0.1:49400/opds/series/2" }) })
    wait(2500)
    shot("opds-books")
    run(() => { const s = Nav.shell.topScreen(); if (hasFake() && s.books && s.books.length) s.readForTour(0) })
    wait(3500)
    shot("opds-reader-stream")
    run(() => { if (win.readerItem) win.readerItem.close() })
    // Following it: the button, then (a moment later) the row in Read, with any new chapters.
    run(() => { const s = Nav.shell.topScreen(); if (hasFake() && s.followForTour) { s.followForTour(); App.checkChaptersSoon() } })
    wait(1200)
    shot("opds-followed")
    run(() => Nav.select("read"))
    wait(5000)
    run(() => Nav.shell.topScreen().scrollTo(0))
    wait(1000)
    shot("read-following")
    run(() => Nav.select("read"))
    // How a slow answer and a failure look.
    run(() => { if (hasFake()) Nav.push("Opds", { serverId: "fake", url: "http://127.0.0.1:49400/opds/slow" }) })
    wait(11000)
    shot("opds-slow")
    run(() => { if (hasFake()) Nav.push("Opds", { serverId: "fake", url: "http://127.0.0.1:49400/opds/error/500" }) })
    wait(2000)
    shot("opds-error")
    run(() => { if (hasFake()) Nav.push("Opds", { serverId: "fake", url: "http://127.0.0.1:49400/opds/search?q=oneshot" }) })
    wait(2000)
    shot("opds-search")
    run(() => { const s = Nav.shell.topScreen(); if (hasFake() && s.books && s.books.length) s.readForTour(0) })
    wait(3500)
    shot("opds-reader-download")
    run(() => { if (win.readerItem) win.readerItem.close() })
    // The Suwayomi on this computer, when the tour's data has it (pierr.exe --check-suwayomi with
    // PIERR_DATA=Pierr-tour installs it): its extensions, its catalog and its Local source.
    const hasLocal = () => App.reading.servers.some(s => s.id === "local")
    run(() => { if (hasLocal()) Nav.push("Sources", { serverId: "local" }) })
    wait(6000)
    shot("suwayomi-sources")
    run(() => { if (hasLocal()) Nav.push("Extensions", { serverId: "local" }) })
    wait(4000)
    // A store's list (its public index; nothing is installed), when the tour is asked to.
    run(() => { if (hasLocal() && Qt.application.arguments.indexOf("--tour-stores") >= 0) Nav.shell.topScreen().addStoreForTour("https://github.com/keiyoushi/extensions") })
    wait(Qt.application.arguments.indexOf("--tour-stores") >= 0 ? 30000 : 1000)
    shot("suwayomi-extensions")
    run(() => { if (hasLocal()) Nav.push("Opds", { serverId: "local" }) })
    wait(5000)
    shot("suwayomi-root")
    run(() => { const s = App.reading.servers.find(x => x.id === "local"); if (s) Nav.push("Opds", { serverId: "local", url: s.url + "/api/opds/v1.2/explore/source/0" }) })
    wait(5000)
    shot("suwayomi-local-source")
    run(() => { const s = Nav.shell.topScreen(); if (hasLocal() && s.folders && s.folders.length) Nav.push("Opds", { serverId: "local", url: s.folders[0].navigation }) })
    wait(6000)
    shot("suwayomi-chapters")
    run(() => { const s = Nav.shell.topScreen(); if (hasLocal() && s.books && s.books.length) s.readForTour(s.books.length - 1) })
    wait(8000)
    shot("suwayomi-reader")
    run(() => { if (win.readerItem) win.readerItem.close() })
    run(() => Bench.finish())

    let index = 0
    let since = Bench.now()
    timer.triggered.connect(() => {
        const step = steps[index]
        if (!step) { timer.stop(); return }
        if (step.wait !== undefined) {
            if (Bench.now() - since < step.wait) return
        } else if (step.until) {
            if (!step.until()) {
                if (Bench.now() - since < 30000) return
                Bench.mark((step.name || "step_" + index) + "_timeout", true)
            }
        } else {
            try { step.run() } catch (e) { console.warn("tour step", index, e) }
        }
        index++
        since = Bench.now()
    })
    timer.start()
}
