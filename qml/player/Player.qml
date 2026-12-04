import QtQuick
import QtQuick.Window
import Pierr

// The player: mpv's video and the controls, in the same scene (no windows on top of windows).
Item {
    id: root
    property var media
    property bool silent: false
    property bool fullscreen: false
    property bool mini: false
    signal closed()
    signal toggleFullscreen()
    signal toggleMini()

    readonly property alias video: video
    readonly property alias controller: controller
    // Fully faded in: the screens below needn't be drawn.
    readonly property bool covering: backdrop.opacity === 1

    readonly property var status: controller.status
    readonly property var playback: controller.playback
    property string panel: ""
    property real lastMove: Date.now()
    property real now: Date.now()
    readonly property bool busy: status.preparing !== "" || status.error !== ""
    readonly property var tv: controller.cast.here ? controller.cast.state : null
    // While the TV plays it, the bar follows the TV.
    readonly property bool onTv: !!tv && tv.durationMs > 0
    readonly property real positionMs: onTv ? tv.positionMs : playback.positionMs
    readonly property real durationMs: onTv ? tv.durationMs : playback.durationMs
    readonly property bool paused: tv ? !tv.playing : playback.paused
    readonly property bool controlsShown: busy || !!tv || playback.paused || status.ended || panel !== "" || now - lastMove < 2500

    focus: true

    function close() {
        controller.close()
        root.closed()
    }
    function togglePanel(name) { panel = panel === name ? "" : name }
    function clock(ms) {
        const s = Math.max(0, Math.floor((ms || 0) / 1000))
        const h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60), sec = s % 60
        const two = n => (n < 10 ? "0" : "") + n
        return h > 0 ? h + ":" + two(m) + ":" + two(sec) : m + ":" + two(sec)
    }

    Timer { interval: 250; running: true; repeat: true; onTriggered: root.now = Date.now() }

    Rectangle {
        id: backdrop
        anchors.fill: parent
        color: "black"
        opacity: 0
        Component.onCompleted: opacity = 1
        Behavior on opacity { NumberAnimation { duration: 160 } }
    }

    MpvItem {
        id: video
        anchors.fill: parent
        silent: root.silent
        opacity: started ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 220 } }
    }

    PlayerController {
        id: controller
        mpv: video
        Component.onCompleted: start(root.media)
        onExitRequested: root.close()
    }
    // A new request while open (Continue, next episode from elsewhere).
    onMediaChanged: if (media && controller.status.request && media.stream !== controller.status.request.stream) controller.start(media)

    // A click pauses or plays; a double click goes full screen (and undoes the click's pause).
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: root.controlsShown ? Qt.ArrowCursor : Qt.BlankCursor
        onPositionChanged: root.lastMove = Date.now()
        onClicked: {
            if (root.panel !== "") {
                root.panel = ""
                return
            }
            controller.togglePause()
        }
        onDoubleClicked: {
            controller.togglePause()
            if (root.mini) root.toggleMini()
            else root.toggleFullscreen()
        }
    }

    // Loading: the backdrop dimmed, a spinner, and the torrent's peers.
    Item {
        anchors.fill: parent
        visible: !root.status.error && (root.status.preparing !== "" || root.playback.buffering)
        Image {
            anchors.fill: parent
            visible: root.status.preparing !== "" && root.status.request && !!root.status.request.backdrop
            source: visible ? Theme.img(root.status.request.backdrop, "w1280") : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            Rectangle { anchors.fill: parent; color: "#B3000000" }
        }
        Column {
            anchors.centerIn: parent
            spacing: 14
            Spinner { anchors.horizontalCenter: parent.horizontalCenter; running: true; width: 48; height: 48 }
            Label {
                visible: root.status.preparing !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.status.preparing
                style: Theme.titleMedium
            }
            Label {
                visible: !!root.status.torrent
                anchors.horizontalCenter: parent.horizontalCenter
                style: Theme.bodyMedium
                color: Theme.textDim
                text: {
                    const t = root.status.torrent
                    if (!t) return ""
                    if (t.peers === 0) return S.t("player_finding_peers")
                    return S.p("player_peers_speed", t.peers, [t.peers, (t.downloadBps / 1048576).toFixed(1) + " MB/s"])
                }
            }
        }
    }

    // Errors: in the middle.
    Rectangle {
        visible: root.status.error !== ""
        anchors.centerIn: parent
        width: Math.min(520, parent.width - 64)
        height: errorColumn.implicitHeight + 56
        radius: 18
        color: "#E0101318"
        Column {
            id: errorColumn
            anchors.centerIn: parent
            width: parent.width - 56
            spacing: 8
            Label { width: parent.width; text: S.t("player_error_title"); style: Theme.titleLarge; horizontalAlignment: Text.AlignHCenter }
            Label { width: parent.width; text: root.status.error; style: Theme.bodyMedium; color: Theme.textDim; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap }
            Item { width: 1; height: 10 }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 10
                PillButton { text: S.t("common_retry"); icon: "refresh"; primary: true; onClicked: controller.retry() }
                PillButton { text: S.t("player_exit"); icon: "back"; onClicked: root.close() }
            }
        }
    }

    // Playing on a TV: what it is doing, and the way back.
    Rectangle {
        visible: !!root.tv
        anchors.centerIn: parent
        width: Math.min(520, parent.width - 64)
        height: castColumn.implicitHeight + 56
        radius: 18
        color: "#E0101318"
        // Takes the click, so what is behind doesn't get it too.
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds }
        Column {
            id: castColumn
            anchors.centerIn: parent
            width: parent.width - 56
            spacing: 10
            Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "cast"; size: 40; color: Theme.accent }
            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                style: Theme.titleMedium
                text: {
                    const t = root.tv
                    if (!t) return ""
                    if (t.failed) return S.t("cast_failed")
                    if (t.connecting) return S.t("cast_connecting") + " " + t.name
                    return S.t("cast_playing_on", [t.name])
                }
            }
            Label {
                visible: !!root.tv && root.tv.durationMs > 0
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: root.tv ? root.clock(root.tv.positionMs) + " / " + root.clock(root.tv.durationMs) : ""
                style: Theme.bodyMedium
                color: Theme.textDim
            }
            Item { width: 1; height: 6 }
            PillButton { anchors.horizontalCenter: parent.horizontalCenter; text: S.t("desktop_cast_back"); icon: "back"; onClicked: controller.stopCasting() }
        }
    }

    // The mini player's controls: play or pause, back to the window, close; moved by dragging,
    // resized from its corners.
    Item {
        anchors.fill: parent
        visible: root.mini
        HoverHandler { id: miniHover }
        DragHandler {
            target: null
            onActiveChanged: if (active) root.Window.window.startSystemMove()
        }
        Rectangle {
            anchors.fill: parent
            color: "#66000000"
            opacity: miniHover.hovered || root.paused ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 150 } }
            ControlButton {
                anchors.centerIn: parent
                icon: root.paused ? "play" : "pause"
                size: 50
                onClicked: controller.togglePause()
            }
            Row {
                anchors { right: parent.right; top: parent.top; margins: 8 }
                spacing: 6
                ControlButton { icon: "pip"; onClicked: root.toggleMini() }
                ControlButton { icon: "close"; onClicked: root.close() }
            }
            ProgressLine { fraction: root.durationMs > 0 ? root.positionMs / root.durationMs : 0 }
        }
        Repeater {
            model: [Qt.TopEdge | Qt.LeftEdge, Qt.TopEdge | Qt.RightEdge, Qt.BottomEdge | Qt.LeftEdge, Qt.BottomEdge | Qt.RightEdge]
            delegate: Item {
                required property int modelData
                width: 18
                height: 18
                x: modelData & Qt.LeftEdge ? 0 : parent.width - width
                y: modelData & Qt.TopEdge ? 0 : parent.height - height
                HoverHandler { cursorShape: (modelData === (Qt.TopEdge | Qt.LeftEdge) || modelData === (Qt.BottomEdge | Qt.RightEdge)) ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor }
                DragHandler {
                    target: null
                    onActiveChanged: if (active) root.Window.window.startSystemResize(modelData)
                }
            }
        }
    }

    // Top and bottom bars.
    Item {
        anchors.fill: parent
        visible: !root.mini && opacity > 0
        opacity: root.controlsShown ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }

        Rectangle {
            anchors { left: parent.left; right: parent.right; top: parent.top }
            height: 110
            gradient: Gradient {
                GradientStop { position: 0; color: "#CC000000" }
                GradientStop { position: 1; color: "transparent" }
            }
            Row {
                anchors { left: parent.left; leftMargin: 24; verticalCenter: parent.verticalCenter; verticalCenterOffset: -12 }
                spacing: 16
                ControlButton { icon: "back"; onClicked: root.close() }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    Label { text: root.status.request ? root.status.request.title : ""; style: Theme.titleLarge; color: "white" }
                    Label {
                        visible: text !== ""
                        text: root.status.request ? root.status.request.displaySubtitle : ""
                        style: Theme.bodyMedium
                        color: "#CCFFFFFF"
                    }
                }
            }
            Row {
                anchors { right: parent.right; rightMargin: 24; verticalCenter: parent.verticalCenter; verticalCenterOffset: -12 }
                spacing: 10
                ControlButton {
                    objectName: "handOffButton"
                    visible: !!root.status.canHandOff
                    icon: "devices"
                    hint: S.t("player_handoff")
                    onClicked: controller.handOff()
                }
                ControlButton { icon: "cast"; active: root.panel === "cast"; onClicked: root.togglePanel("cast") }
                ControlButton { icon: "subtitles"; active: root.panel === "tracks"; onClicked: root.togglePanel("tracks") }
                ControlButton { icon: "tune"; active: root.panel === "sound"; onClicked: root.togglePanel("sound") }
                ControlButton { icon: "pause-circle"; active: root.panel === "sleep" || !!root.status.sleep; onClicked: root.togglePanel("sleep") }
            }
        }

        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 130
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 1; color: "#E0000000" }
            }
            Column {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 24; bottomMargin: 14 }
                spacing: 4
                SeekBar {
                    width: parent.width
                    position: root.positionMs
                    duration: root.durationMs
                    loaded: root.onTv ? [] : root.playback.loaded || []
                    onSeekTo: ms => controller.seekTo(ms)
                }
                Item {
                    width: parent.width
                    height: 52
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 12
                        ControlButton { icon: root.paused ? "play" : "pause"; size: 50; onClicked: controller.togglePause() }
                        ControlButton { icon: "replay10"; onClicked: controller.seekBy(-10) }
                        ControlButton { icon: "forward10"; onClicked: controller.seekBy(10) }
                        Row {
                            spacing: 6
                            anchors.verticalCenter: parent.verticalCenter
                            ControlButton { id: volumeButton; icon: root.playback.muted ? "volume-off" : "audio"; active: root.playback.muted; onClicked: controller.toggleMute() }
                            Slider {
                                width: volumeHover.hovered ? 120 : 0
                                visible: width > 0
                                clip: true
                                anchors.verticalCenter: parent.verticalCenter
                                value: root.playback.muted ? 0 : root.playback.volume / 100
                                onMoved: v => controller.setVolume(Math.round(v * 100))
                                Behavior on width { NumberAnimation { duration: 150 } }
                            }
                            HoverHandler { id: volumeHover }
                        }
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            text: root.clock(root.positionMs) + " / " + root.clock(root.durationMs)
                            style: Theme.labelLarge
                            color: "white"
                            font.features: { "tnum": 1 }
                        }
                    }
                    Row {
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        spacing: 12
                        PillButton { visible: root.status.hasNext; text: S.t("player_next_episode") + "  (N)"; icon: "skip-next"; onClicked: controller.playNext() }
                        ControlButton { icon: "pip"; onClicked: root.toggleMini() }
                        ControlButton { icon: root.fullscreen ? "fullscreen-exit" : "fullscreen"; onClicked: root.toggleFullscreen() }
                    }
                }
            }
        }
    }

    // Skip intro, while the intro is likely on.
    PillButton {
        visible: root.status.introVisible === true
        anchors { right: parent.right; rightMargin: 32; bottom: parent.bottom; bottomMargin: 130 }
        text: S.t("player_skip_intro") + "  (S)"
        icon: "forward10"
        onClicked: controller.skipIntro()
    }

    // A torrent loading with nobody sharing it: another source, or keep waiting. It goes away by
    // itself when a peer shows up.
    Rectangle {
        objectName: "noPeersCard"
        visible: !!root.status.noPeers && root.status.error === "" && !root.mini && !root.tv
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 150 }
        width: Math.min(460, parent.width - 48)
        height: noPeersColumn.implicitHeight + 40
        radius: 20
        color: "#E6101318"
        // Takes the click, so the video behind doesn't pause.
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds }
        Column {
            id: noPeersColumn
            anchors.centerIn: parent
            width: parent.width - 40
            spacing: 6
            Label { width: parent.width; text: S.t("player_no_peers_title"); style: Theme.titleMedium; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap }
            Label {
                width: parent.width
                text: S.p("player_no_peers_body", root.status.noPeersSeconds, [root.status.noPeersSeconds])
                style: Theme.bodyMedium
                color: Theme.textDim
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
            }
            Item { width: 1; height: 10 }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 10
                PillButton { text: S.t("player_keep_waiting"); icon: "close"; onClicked: controller.keepWaiting() }
                // Asking the addons again needs the title's IMDb id.
                PillButton {
                    visible: !!root.status.request && !!root.status.request.imdbId
                    text: S.t("player_try_other_stream")
                    icon: "refresh"
                    primary: true
                    onClicked: controller.tryAnotherStream()
                }
            }
        }
    }

    // The end of an episode: the next one, with a countdown when it's ready.
    Rectangle {
        id: nextCard
        readonly property var next: root.status.nextUp
        readonly property bool shown: root.status.ended && root.status.hasNext
        property int countdown: 0
        visible: shown
        anchors { right: parent.right; rightMargin: 32; bottom: parent.bottom; bottomMargin: 130 }
        width: 420
        height: 112
        radius: 18
        color: "#E6101318"
        onShownChanged: countdown = shown && next && controller.autoplayNext && !root.status.stoppedByTimer ? 5 : 0
        onNextChanged: if (shown && next && countdown === 0 && controller.autoplayNext && !root.status.stoppedByTimer) countdown = 5
        Timer {
            interval: 1000
            repeat: true
            running: nextCard.shown && nextCard.countdown > 0
            onTriggered: {
                nextCard.countdown--
                if (nextCard.countdown === 0) controller.playNext()
            }
        }
        Row {
            anchors { fill: parent; margins: 14 }
            spacing: 14
            RoundImage {
                width: 150; height: 84; radius: 10
                anchors.verticalCenter: parent.verticalCenter
                source: nextCard.next && nextCard.next.still ? Theme.img(nextCard.next.still, "w300") : ""
            }
            Column {
                width: parent.width - 164
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                Label { text: S.t("player_next_episode"); style: Theme.labelLarge; color: Theme.accent }
                Label { width: parent.width; text: nextCard.next ? nextCard.next.displaySubtitle : S.t("player_finding_next"); style: Theme.bodyMedium; wrapMode: Text.WordWrap; maximumLineCount: 2 }
                PillButton {
                    text: nextCard.countdown > 0 ? S.t("player_watch_now_countdown", [nextCard.countdown]) : S.t("player_watch_now")
                    icon: "play"
                    primary: true
                    onClicked: controller.playNext()
                }
            }
        }
    }

    PlayerPanels {
        anchors { right: parent.right; rightMargin: 24; top: parent.top; topMargin: 90; bottom: parent.bottom; bottomMargin: 120 }
        panel: root.panel
        controller: controller
        onDone: root.panel = ""
    }

    Keys.onPressed: e => {
        root.lastMove = Date.now()
        switch (e.key) {
        case Qt.Key_Space: case Qt.Key_K: controller.togglePause(); break
        case Qt.Key_Left: case Qt.Key_J: controller.seekBy(-10); break
        case Qt.Key_Right: case Qt.Key_L: controller.seekBy(10); break
        case Qt.Key_Up: controller.changeVolume(5); break
        case Qt.Key_Down: controller.changeVolume(-5); break
        case Qt.Key_M: controller.toggleMute(); break
        case Qt.Key_F: case Qt.Key_F11: root.toggleFullscreen(); break
        case Qt.Key_N: if (root.status.hasNext) controller.playNext(); break
        case Qt.Key_P: root.toggleMini(); break
        case Qt.Key_S: if (root.status.introVisible) controller.skipIntro(); break
        case Qt.Key_Escape:
            if (root.panel !== "") root.panel = ""
            else if (root.mini) root.toggleMini()
            else if (root.fullscreen) root.toggleFullscreen()
            else root.close()
            break
        default: return
        }
        e.accepted = true
    }
}
