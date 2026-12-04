import QtQuick
import QtQuick.Window
import Qt.labs.platform as Platform
import Pierr
import "BenchRun.js" as BenchRun
import "TourRun.js" as TourRun

Window {
    id: win
    width: 1360
    height: 860
    minimumWidth: 960
    minimumHeight: 600
    color: Theme.bg
    title: "Pierr"

    // What the player shows (a PlaybackRequest map), or null.
    property var playing: null
    // What the reader shows (a ComicLibrary read request), or null.
    property var reading: null
    /** The open reader (for --tour). */
    readonly property alias readerItem: reader.item
    property bool wasMaximized: false
    readonly property bool fullscreen: visibility === Window.FullScreen
    // The mini player: the video alone, small, over the other windows, in a corner.
    property bool mini: false
    property var beforeMini: null

    // Set when the user really quits (the tray menu): closing the window otherwise hides it.
    property bool quitting: false

    onClosing: close => {
        if (quitting || benchMode || tourMode || !tray.available || !App.settings.values.closeToTray) return
        close.accepted = false
        if (playing) closePlayer()
        if (reading) closeReader()
        hide()
        if (!App.settings.values.trayHintShown) {
            tray.showMessage(S.t("tray_still_here_title"), S.t("tray_still_here_text"))
            App.settings.set("trayHintShown", true)
        }
    }
    function bringBack() {
        if (visibility === Window.Hidden || visibility === Window.Minimized) showNormal()
        raise()
        requestActivate()
    }
    function quitApp() {
        quitting = true
        Qt.quit()
    }
    /** A notification's click: a title's page, a screen, a tab, or something to resume (by its
     *  progress key: "keep watching here"). */
    function runAction(action) {
        if (!action) return
        if (playing && !mini) return
        if (action.resume) {
            const entry = App.progressEntry(action.resume)
            if (entry) resume(entry)
            return
        }
        if (action.tab) Nav.select(action.tab)
        if (action.screen) Nav.push(action.screen, action.props || {})
    }
    /** Something to open: dropped on the window, or handed over by another Pierr. */
    function openDropped(r) {
        switch (r.kind) {
        case "video":
            if (reading) closeReader()
            play(r.request)
            return true
        case "subtitle":
            if (player.item && playing) {
                player.item.controller.addSubtitleFile(r.path)
                toasts.show(S.t("drop_subtitle_added"))
            } else toasts.show(S.t("drop_subtitle_needs_video"))
            return true
        case "comic":
            if (playing) closePlayer()
            read(r.request)
            return true
        default:
            toasts.show(r.reason || S.t("drop_unsupported"))
            return false
        }
    }

    function play(request) { playing = request }
    function read(request) { reading = request }
    function closeReader() {
        if (fullscreen) toggleFullscreen()
        reading = null
    }
    /** A Continue entry: from its download, its last source, or its page (which picks one). */
    function resume(entry) {
        const request = App.resumeRequest(entry)
        if (request) play(request)
        else Nav.push("Detail", { mediaType: entry.type, tmdbId: entry.tmdbId, autoplay: true, season: entry.season === undefined || entry.season === null ? -1 : entry.season })
    }
    function toast(text) { toasts.show(text) }
    function closePlayer() {
        if (mini) toggleMini()
        if (fullscreen) toggleFullscreen()
        playing = null
    }
    function toggleMini() {
        if (!mini) {
            if (fullscreen) toggleFullscreen()
            beforeMini = { x: x, y: y, width: width, height: height, maximized: visibility === Window.Maximized }
            if (beforeMini.maximized) showNormal()
            mini = true
            flags = Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
            const w = 480, h = 270
            minimumWidth = 240
            minimumHeight = 135
            App.placeWindow(win, screen.virtualX + screen.desktopAvailableWidth - w - 24, screen.virtualY + screen.desktopAvailableHeight - h - 24, w, h)
        } else {
            mini = false
            flags = Qt.Window
            // After Windows has put the frame back (the geometry is the inside of the frame).
            const g = beforeMini
            Qt.callLater(() => {
                if (g) App.placeWindow(win, g.x, g.y, g.width, g.height)
                minimumWidth = 960
                minimumHeight = 600
                if (g && g.maximized) showMaximized()
            })
            requestActivate()
        }
    }
    function toggleFullscreen() {
        if (fullscreen) {
            if (wasMaximized) showMaximized(); else showNormal()
        } else {
            wasMaximized = visibility === Window.Maximized
            showFullScreen()
        }
    }

    Component.onCompleted: {
        Nav.window = win
        if (tourMode) TourRun.start(win, Nav, bench, benchTimer)
        if (benchMode) BenchRun.start(win, () => Nav.home, player, bench, benchScroll, benchTimer)
    }

    // A new interface language redraws everything (like the Compose app did).
    Loader {
        id: shellLoader
        anchors.fill: parent
        sourceComponent: Shell {}
        // Not drawn under an opaque player.
        visible: !(player.item && player.item.covering) && !reader.active
        enabled: !player.active && !reader.active
        Connections {
            target: S
            function onLanguageChanged() {
                shellLoader.active = false
                shellLoader.active = true
            }
        }
    }

    Loader {
        id: player
        anchors.fill: parent
        active: win.playing !== null
        // The keys (space, arrows) go to it, not to a field left focused behind it.
        focus: active
        onLoaded: item.forceActiveFocus()
        sourceComponent: Player {
            media: win.playing
            silent: benchMode
            fullscreen: win.fullscreen
            mini: win.mini
            onClosed: win.closePlayer()
            onToggleFullscreen: {
                if (win.mini) win.toggleMini()
                win.toggleFullscreen()
            }
            onToggleMini: win.toggleMini()
        }
    }

    Loader {
        id: reader
        anchors.fill: parent
        active: win.reading !== null
        focus: active
        onLoaded: item.forceActiveFocus()
        sourceComponent: Reader {
            request: win.reading
            fullscreen: win.fullscreen
            onClosed: win.closeReader()
            onToggleFullscreen: win.toggleFullscreen()
        }
    }

    // Files dropped on the window: a video, a .torrent or magnet link plays; a subtitle joins the
    // video playing; a comic opens in the reader.
    DropArea {
        id: drops
        anchors.fill: parent
        onDropped: drop => {
            if (win.openDropped(App.dropped(drop.hasUrls ? drop.urls : [], drop.hasText ? drop.text : ""))) drop.accept()
        }
    }
    Rectangle {
        anchors.fill: parent
        visible: drops.containsDrag
        color: "#CC07080B"
        border.color: Theme.accent
        border.width: 2
        Label {
            anchors.centerIn: parent
            style: Theme.headlineSmall
            text: S.t("drop_to_open")
        }
    }

    Toasts { id: toasts }
    Connections {
        target: App
        function onNotice(text) { toasts.show(text) }
        function onNotify(title, text, action) {
            if (tray.available && tray.visible) {
                tray.action = action
                tray.showMessage(title, text)
            } else toasts.show(title + " · " + text)
        }
        function onOpenRequested(args) {
            win.bringBack()
            for (const a of args) win.openDropped(App.dropped([], a))
        }
    }

    // The notification area: open, quit, and the notifications' clicks.
    Platform.SystemTrayIcon {
        id: tray
        property var action: null
        visible: !benchMode && !tourMode
        icon.source: "qrc:/qt/qml/Pierr/resources/icon.png"
        tooltip: "Pierr"
        onActivated: reason => { if (reason !== Platform.SystemTrayIcon.Context) win.bringBack() }
        onMessageClicked: {
            win.bringBack()
            win.runAction(action)
            action = null
        }
        menu: Platform.Menu {
            Platform.MenuItem { text: S.t("tray_open"); onTriggered: win.bringBack() }
            Platform.MenuItem { text: S.t("tray_quit"); onTriggered: win.quitApp() }
        }
    }
    // The installer is running: close so it can replace the files. Through quitApp(): Qt.quit()
    // first closes the window, and with "close to the notification area" on that only hid it, so
    // the old version kept running (and took over the new one when it opened).
    Connections {
        target: Updater
        function onQuitRequested() { win.quitApp() }
    }

    Shortcut { sequence: "F11"; onActivated: win.toggleFullscreen() }

    // --bench (BenchRun.js).
    NumberAnimation { id: benchScroll; property: "contentY"; from: 0; to: 2400; duration: 2500 }
    Timer { id: benchTimer; interval: 16; repeat: true; property var lastLogged }
}
