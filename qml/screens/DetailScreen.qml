import QtQuick
import Pierr

// A title's page: backdrop and actions, where to watch, seasons and episodes, saga, cast, more
// like this; and the sources list over it.
Item {
    id: screen
    property string mediaType
    property int tmdbId
    property bool autoplay: false
    property int season: -1

    readonly property var details: dm.details
    readonly property bool isMovie: mediaType === "Movie"
    readonly property int side: 48

    DetailModel {
        id: dm
        mediaType: screen.mediaType
        tmdbId: screen.tmdbId
        autoplay: screen.autoplay
        initialSeason: screen.season
        onPlayRequest: request => Nav.play(request)
        onMessage: text => Nav.toast(text)
    }

    /** For --tour. */
    function scrollTo(y) { page.scrollTo(y, false) }
    // For --tour.
    function chooseSource() { dm.chooseSource() }

    function key(season, episode) {
        return screen.isMovie ? "movie:" + screen.tmdbId : "tv:" + screen.tmdbId + ":" + season + ":" + episode
    }

    ScrollPage {
        id: page
        anchors.fill: parent
        visible: screen.details !== undefined && screen.details !== null
        bottomPadding: 48

        // --- Hero ---------------------------------------------------------------------------
        Item {
            width: page.width
            // A long overview makes it taller instead of covering the top of the backdrop.
            height: Math.max(560, heroText.implicitHeight + 140)
            Image {
                anchors.fill: parent
                source: screen.details ? (screen.details.item.backdropPath ? Theme.img(screen.details.item.backdropPath, "w1280")
                                                                            : Theme.img(screen.details.item.posterPath, "w780")) : ""
                sourceSize.width: 1280
                fillMode: Image.PreserveAspectCrop
                verticalAlignment: Image.AlignTop
                asynchronous: true
                mipmap: true
                opacity: status === Image.Ready ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 300 } }
            }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(0.027, 0.031, 0.043, 0.96) }
                    GradientStop { position: 0.42; color: Qt.rgba(0.027, 0.031, 0.043, 0.55) }
                    GradientStop { position: 0.75; color: "transparent" }
                }
            }
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: parent.height * 0.45
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 1.0; color: Theme.bg }
                }
            }
            Column {
                id: heroText
                x: screen.side
                width: Math.min(640, page.width - 2 * screen.side)
                spacing: 0
                anchors { bottom: parent.bottom; bottomMargin: 8 }

                Image {
                    id: logo
                    source: screen.details && screen.details.logoPath ? Theme.img(screen.details.logoPath, "w500") : ""
                    sourceSize.height: 260
                    height: 130
                    width: Math.min(420, implicitWidth * height / Math.max(1, implicitHeight))
                    fillMode: Image.PreserveAspectFit
                    horizontalAlignment: Image.AlignLeft
                    verticalAlignment: Image.AlignBottom
                    asynchronous: true
                    visible: source != "" && status === Image.Ready
                }
                Item { width: 1; height: 130; visible: !logo.visible && dm.partial }
                Label {
                    visible: !logo.visible && !dm.partial
                    width: parent.width
                    text: screen.details ? screen.details.item.title : ""
                    style: Theme.displaySmall
                    wrapMode: Text.WordWrap
                    maximumLineCount: 3
                }
                Item { width: 1; height: 14 }
                Row {
                    spacing: 10
                    Icon { visible: !!screen.details && screen.details.item.rating > 0; name: "star"; color: Theme.gold; size: 15; anchors.verticalCenter: parent.verticalCenter }
                    Label {
                        visible: !!screen.details && screen.details.item.rating > 0
                        text: screen.details ? screen.details.item.rating.toFixed(1) : ""
                        style: Theme.labelLarge
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        style: Theme.labelLarge
                        color: Theme.textDim
                        text: {
                            const d = screen.details
                            if (!d) return ""
                            const parts = []
                            if (d.item.year) parts.push(d.item.year)
                            if (screen.isMovie) {
                                const rt = d.runtime
                                if (rt > 0) parts.push(rt >= 60 ? S.t("detail_runtime_hm", [Math.floor(rt / 60), rt % 60]) : S.t("detail_runtime_min", [rt]))
                            } else if (!dm.partial) {
                                parts.push(S.p("detail_seasons", d.seasons.length, [d.seasons.length]))
                            }
                            return parts.join("  ·  ")
                        }
                    }
                    Rectangle {
                        visible: !!screen.details && !!screen.details.certification
                        anchors.verticalCenter: parent.verticalCenter
                        width: cert.implicitWidth + 10
                        height: cert.implicitHeight + 2
                        radius: 4
                        color: "transparent"
                        border.color: "#40FFFFFF"
                        Label { id: cert; anchors.centerIn: parent; text: screen.details ? screen.details.certification || "" : ""; style: Theme.labelSmall; color: Theme.textDim }
                    }
                }
                Label {
                    visible: !!screen.details && screen.details.genres.length > 0
                    topPadding: 8
                    text: screen.details ? screen.details.genres.join("  ·  ") : ""
                    style: Theme.labelMedium
                    color: Theme.accent
                }
                Item { width: 1; height: 20 }
                Flow {
                    width: page.width - 2 * screen.side
                    spacing: 10
                    PillButton { text: dm.mainLabel; icon: "play"; primary: true; onClicked: dm.playMain() }
                    // Resuming skips the sources list; this is the way back to it (dead torrent, other quality).
                    PillButton { visible: dm.resumesDirectly; text: S.t("detail_streams"); onClicked: dm.chooseSource() }
                    PillButton {
                        text: S.t(dm.inWatchlist ? "detail_in_list" : "detail_add_to_list")
                        icon: dm.inWatchlist ? "check" : "add"
                        onClicked: dm.toggleWatchlist()
                    }
                    PillButton {
                        readonly property bool watched: dm.watched.indexOf(screen.key()) >= 0
                        visible: screen.isMovie && !dm.partial
                        text: S.t(watched ? "watched_movie_done" : "watched_movie_mark")
                        icon: watched ? "check-circle" : "visibility"
                        onClicked: dm.setMovieWatched(!watched)
                    }
                    RoundIconButton {
                        visible: dm.alerts !== undefined && dm.alerts !== null
                        size: 46
                        icon: dm.alerts ? "bell" : "bell-off"
                        tint: dm.alerts ? Theme.accent : "white"
                        onClicked: dm.toggleAlerts()
                    }
                }
                Row {
                    readonly property var item: dm.downloads[screen.key()]
                    visible: screen.isMovie && item !== undefined
                    topPadding: 10
                    spacing: 6
                    Icon { name: "downloaded"; color: Theme.accent; size: 16 }
                    Label { text: parent.item ? dm.downloadLabel(parent.item) : ""; style: Theme.labelMedium; color: Theme.accent }
                }
                Column {
                    topPadding: 18
                    width: parent.width
                    spacing: 6
                    Label {
                        visible: !!screen.details && !!screen.details.tagline
                        width: parent.width
                        text: screen.details && screen.details.tagline ? "“" + screen.details.tagline + "”" : ""
                        style: Theme.titleSmall
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        id: overview
                        property bool expanded: false
                        visible: text !== ""
                        width: parent.width
                        text: screen.details ? screen.details.item.overview || "" : ""
                        style: Theme.bodyMedium
                        color: Theme.textDim
                        wrapMode: Text.WordWrap
                        maximumLineCount: expanded ? 100 : 3
                        lineHeight: 1.2
                        TapHandler { onTapped: overview.expanded = !overview.expanded }
                    }
                }
            }
        }

        // --- Where to watch -----------------------------------------------------------------
        Column {
            readonly property var providers: screen.details ? screen.details.providers : null
            visible: !!providers && !providers.isEmpty
            x: screen.side
            width: page.width - 2 * screen.side
            topPadding: 26
            spacing: 12
            Label { text: S.t("detail_where_to_watch"); style: Theme.titleLarge }
            Repeater {
                model: parent.providers ? [["providers_stream", parent.providers.stream], ["providers_free", parent.providers.free],
                                           ["providers_rent", parent.providers.rent], ["providers_buy", parent.providers.buy]].filter(p => p[1].length > 0) : []
                delegate: Row {
                    required property var modelData
                    spacing: 10
                    Label { width: 110; text: S.t(modelData[0]); style: Theme.labelLarge; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                    Repeater {
                        model: modelData[1].slice(0, 12)
                        delegate: RoundImage {
                            required property var modelData
                            width: 44; height: 44; radius: 10
                            source: Theme.img(modelData.logoPath, "w92")
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: { const p = screen.details.providers; if (p.link) App.openUrl(p.link) } }
                        }
                    }
                }
            }
            Label { text: S.t("providers_source"); style: Theme.labelSmall; color: Theme.textFaint }
        }

        // --- Seasons and episodes ------------------------------------------------------------
        Column {
            visible: !screen.isMovie && !!screen.details && screen.details.seasons.length > 0
            width: page.width
            topPadding: 30
            spacing: 14

            readonly property var released: (dm.episodes || []).filter(e => e.released)
            readonly property bool seasonWatched: released.length > 0 && released.every(e => dm.watched.indexOf(screen.key(e.season, e.number)) >= 0)

            Item {
                x: screen.side
                width: page.width - 2 * screen.side
                height: 46
                Label { text: S.t("common_episodes"); style: Theme.titleLarge; anchors.verticalCenter: parent.verticalCenter }
                Row {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Spinner { visible: dm.seasonBusy; running: true; width: 22; height: 22; anchors.verticalCenter: parent.verticalCenter }
                    PillButton {
                        visible: !dm.seasonBusy && parent.parent.parent.released.length > 0
                        text: S.t("detail_download_season")
                        icon: "download"
                        onClicked: seasonDialog.shown = true
                    }
                    PillButton {
                        readonly property bool done: parent.parent.parent.seasonWatched
                        visible: parent.parent.parent.released.length > 0
                        text: S.t(done ? "watched_season_done" : "watched_season_mark")
                        icon: done ? "check-circle" : "visibility"
                        onClicked: dm.setEpisodesWatched(parent.parent.parent.released, !done)
                    }
                }
            }
            HRow {
                gutter: screen.side
                rowHeight: 40
                arrowCenter: 18
                spacing: 8
                model: screen.details ? screen.details.seasons : []
                delegate: Chip {
                    required property var modelData
                    text: screen.details.seasons.length > 1 || !modelData.name ? S.t("common_season_n", [modelData.number]) : modelData.name
                    active: modelData.number === dm.season
                    onClicked: dm.selectSeason(modelData.number)
                }
            }
            Item {
                width: page.width
                height: 140
                visible: dm.episodes === null || dm.episodes === undefined
                Spinner { anchors.centerIn: parent; running: true }
            }
            Repeater {
                model: dm.episodes || []
                delegate: EpisodeRow {
                    required property var modelData
                    episode: modelData
                    x: screen.side - 12
                    width: Math.min(1100, page.width - 2 * screen.side + 24)
                    progress: dm.progress[screen.key(modelData.season, modelData.number)]
                    watched: dm.watched.indexOf(screen.key(modelData.season, modelData.number)) >= 0
                    download: dm.downloads[screen.key(modelData.season, modelData.number)] ? dm.downloadLabel(dm.downloads[screen.key(modelData.season, modelData.number)]) : ""
                    onClicked: dm.openEpisode(modelData)
                    onToggleWatched: dm.setEpisodesWatched([modelData], !watched)
                }
            }
        }

        // --- Saga -----------------------------------------------------------------------------
        Column {
            visible: dm.saga !== undefined && dm.saga !== null
            width: page.width
            topPadding: 32
            spacing: 14
            Label { x: screen.side; text: dm.saga ? dm.saga.name : ""; style: Theme.titleLarge }
            HRow {
                id: sagaRow
                gutter: screen.side
                rowHeight: 255
                arrowCenter: 112
                model: dm.saga ? dm.saga.parts : []
                delegate: PosterCard {
                    required property var modelData
                    readonly property bool current: modelData.id === screen.tmdbId
                    item: modelData
                    cardWidth: 150
                    caption: current ? S.t("detail_saga_here") : (modelData.year || "")
                    captionColor: current ? Theme.accent : Theme.textDim
                    highlighted: current
                    onClicked: if (!current) Nav.open(modelData)
                    onRested: Nav.prefetch(modelData)
                }
                Connections {
                    target: dm
                    function onStateChanged() {
                        if (!dm.saga) return
                        const index = dm.saga.parts.findIndex(p => p.id === screen.tmdbId)
                        if (index > 1) sagaRow.list.positionViewAtIndex(index - 1, ListView.Beginning)
                    }
                }
            }
        }

        // --- Cast -----------------------------------------------------------------------------
        Column {
            visible: !!screen.details && screen.details.cast.length > 0
            width: page.width
            topPadding: 32
            spacing: 14
            Label { x: screen.side; text: S.t("detail_cast"); style: Theme.titleLarge }
            HRow {
                gutter: screen.side
                rowHeight: 150
                arrowCenter: 46
                spacing: 18
                model: screen.details ? screen.details.cast : []
                delegate: Column {
                    required property var modelData
                    width: 104
                    spacing: 8
                    Item {
                        width: 92; height: 92
                        anchors.horizontalCenter: parent.horizontalCenter
                        RoundImage {
                            anchors.fill: parent
                            radius: 46
                            source: modelData.profilePath ? Theme.img(modelData.profilePath, "w185") : ""
                        }
                        Icon { visible: !modelData.profilePath; anchors.centerIn: parent; name: "person"; color: Theme.textFaint; size: 36 }
                        Rectangle { anchors.fill: parent; radius: 46; color: "transparent"; border.width: castHover.hovered ? 2 : 0; border.color: Theme.accent }
                    }
                    Label {
                        width: parent.width
                        text: modelData.name
                        style: Theme.labelLarge
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                    }
                    Label {
                        width: parent.width
                        visible: !!modelData.character
                        text: modelData.character || ""
                        style: Theme.labelSmall
                        color: Theme.textFaint
                        horizontalAlignment: Text.AlignHCenter
                    }
                    HoverHandler { id: castHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: Nav.openPerson(modelData, screen.details.imdbId) }
                }
            }
        }

        // --- More like this -------------------------------------------------------------------
        Column {
            visible: !!screen.details && screen.details.recommendations.length > 0
            width: page.width
            topPadding: 32
            spacing: 14
            Label { x: screen.side; text: S.t("detail_more_like_this"); style: Theme.titleLarge }
            HRow {
                gutter: screen.side
                rowHeight: 255
                arrowCenter: 112
                model: screen.details ? screen.details.recommendations : []
                delegate: PosterCard {
                    required property var modelData
                    item: modelData
                    cardWidth: 150
                    onClicked: Nav.open(modelData)
                    onRested: Nav.prefetch(modelData)
                }
            }
        }
    }

    Spinner {
        anchors.centerIn: parent
        running: !page.visible && dm.error === ""
    }
    CenteredMessage {
        visible: !page.visible && dm.error !== ""
        title: S.t("detail_error_title")
        body: dm.error
        actionText: S.t("common_retry")
        onAction: dm.load()
    }

    RoundIconButton {
        x: 20
        y: 18
        icon: "back"
        onClicked: Nav.back()
    }

    Dialog {
        id: seasonDialog
        readonly property int count: (dm.episodes || []).filter(e => e.released).length
        title: S.t("detail_download_season_title", [dm.season])
        body: S.p("detail_download_season_body", count, [count])
        confirmText: S.t("detail_download_season_go")
        onConfirmed: {
            dm.downloadSeason()
            Nav.toast(S.t("detail_season_looking"))
        }
    }

    // --tour: "Download on…" without an account, with made-up devices.
    function devicesForTour(list) { streamsPanel.devices = list; streamsPanel.askWhere = true }

    StreamsPanel {
        id: streamsPanel
        anchors.fill: parent
        ui: dm.streams
        title: screen.details ? screen.details.item.title : ""
        downloaded: dm.streams ? dm.downloads[screen.key(dm.streams.target.season, dm.streams.target.episode)] : undefined
        torrentsReady: dm.torrentsReady
        onWarm: saved => dm.warmUp(saved)
        onPlayDownloaded: item => dm.playDownloaded(item)
        onDownload: saved => {
            dm.download(dm.streams.target, saved)
            Nav.toast(S.t("detail_downloading_toast"))
        }
        devices: App.devices.others
        askWhere: !!App.settings.values.stremioAuthKey
        onSendTo: (device, saved) => dm.sendDownload(device, dm.streams.target, saved)
        onDismiss: dm.closeStreams()
        onCancelAuto: dm.cancelAuto()
        onPick: saved => dm.pick(dm.streams.target, saved)
    }
}
