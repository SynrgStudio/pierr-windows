import QtQuick
import Pierr

// Continue: what is being watched, new episodes of followed series, and those coming soon.
Item {
    id: screen
    property string mediaType
    property int tmdbId
    property bool autoplay
    property int season: -1

    ContinueModel { id: cm }

    readonly property int columns: Math.max(1, Math.floor((width - 2 * Theme.gutter + 20) / (460 + 20)))
    readonly property real cell: (width - 2 * Theme.gutter - (columns - 1) * 20) / columns
    readonly property bool empty: cm.entries.length === 0 && cm.recent.length === 0 && cm.upcoming.length === 0

    function openShow(ep) {
        cm.rememberShow(ep)
        Nav.push("Detail", { mediaType: "Tv", tmdbId: ep.tmdbId, season: ep.season })
    }

    Label { x: Theme.gutter; y: 28; text: S.t("continue_title"); style: Theme.headlineMedium }

    CenteredMessage {
        visible: screen.empty
        title: S.t("continue_empty_title")
        body: S.t("continue_empty_text")
    }

    ScrollPage {
        visible: !screen.empty
        anchors { fill: parent; topMargin: 80 }
        bottomPadding: 40
        column.spacing: 14

        Label {
            visible: cm.entries.length === 0
            x: Theme.gutter
            text: S.t("continue_nothing_now")
            style: Theme.bodyMedium
            color: Theme.textDim
        }
        Grid {
            x: Theme.gutter
            columns: screen.columns
            columnSpacing: 20
            rowSpacing: 6
            Repeater {
                model: cm.entries
                delegate: Row_ {
                    required property var modelData
                    width: screen.cell
                    image: modelData.still ? Theme.img(modelData.still, "w300") : Theme.img(modelData.backdrop, "w300")
                    fraction: modelData.fraction
                    title: modelData.title
                    line: modelData.season !== undefined && modelData.season !== null
                          ? S.t("continue_episode_label", [modelData.season, modelData.episode]) + (modelData.episodeTitle ? " — " + modelData.episodeTitle : "") : ""
                    meta: (modelData.remainingMin > 0 ? S.t("continue_remaining", [modelData.remainingMin]) : S.t("continue_almost_done")) + " · " + cm.ago(modelData.updatedAt)
                    menu: true
                    onClicked: Nav.resume(modelData)
                    onDetails: Nav.push("Detail", { mediaType: modelData.type, tmdbId: modelData.tmdbId, season: modelData.season === undefined || modelData.season === null ? -1 : modelData.season })
                    onWatched: cm.markWatched(modelData)
                    onRemoved: cm.remove(modelData)
                    onDownloadRest: cm.downloadRest(modelData)
                    // Re-read when the downloads change.
                    canDownloadRest: { App.downloads.items; return !cm.hasDownload(modelData.key) }
                    watchedLabel: S.t(modelData.episode !== undefined && modelData.episode !== null ? "watched_mark_episode" : "watched_mark_movie")
                }
            }
        }

        Label { visible: cm.recent.length > 0; x: Theme.gutter; topPadding: 18; text: S.t("common_new_episodes"); style: Theme.titleLarge }
        Grid {
            x: Theme.gutter
            columns: screen.columns
            columnSpacing: 20
            rowSpacing: 6
            Repeater {
                model: cm.recent
                delegate: Row_ {
                    required property var modelData
                    width: screen.cell
                    image: modelData.still ? Theme.img(modelData.still, "w300") : Theme.img(modelData.backdrop, "w300")
                    title: modelData.show
                    line: S.t("continue_episode_label", [modelData.season, modelData.episode]) + (modelData.name ? " — " + modelData.name : "")
                    meta: cm.airLabel(modelData.airsAt, true)
                    metaAccent: true
                    badge: S.t("continue_new_badge")
                    onClicked: screen.openShow(modelData)
                }
            }
        }

        Label { visible: cm.upcoming.length > 0; x: Theme.gutter; topPadding: 18; text: S.t("continue_coming_soon"); style: Theme.titleLarge }
        Grid {
            x: Theme.gutter
            columns: screen.columns
            columnSpacing: 20
            rowSpacing: 6
            Repeater {
                model: cm.upcoming
                delegate: Row_ {
                    required property var modelData
                    width: screen.cell
                    image: modelData.still ? Theme.img(modelData.still, "w300") : Theme.img(modelData.backdrop, "w300")
                    title: modelData.show
                    line: S.t("continue_episode_label", [modelData.season, modelData.episode]) + (modelData.name ? " — " + modelData.name : "")
                    meta: cm.airLabel(modelData.airsAt, false)
                    onClicked: screen.openShow(modelData)
                }
            }
        }
    }

    component Row_: Rectangle {
        id: row
        property string image
        property real fraction: -1
        property string title
        property string line
        property string meta
        property bool metaAccent: false
        property string badge
        property bool menu: false
        property string watchedLabel
        property bool canDownloadRest: false
        signal clicked()
        signal details()
        signal downloadRest()
        signal watched()
        signal removed()

        height: 128
        radius: 14
        // Its menu over the rows below.
        z: menuBox.visible ? 10 : 0
        color: hover.hovered ? Theme.surface : "transparent"

        Item {
            id: thumb
            x: 8; y: 8
            width: 200; height: 112
            RoundImage { anchors.fill: parent; radius: 10; source: row.image }
            Rectangle {
                visible: row.fraction >= 0
                anchors.centerIn: parent
                width: 38; height: 38; radius: 19
                color: hover.hovered ? Theme.accent : "#66000000"
                border.color: "#55FFFFFF"
                Icon { anchors.centerIn: parent; name: "play"; size: 20; color: hover.hovered ? Theme.accentInk : "white" }
            }
            Item { anchors.fill: parent; visible: row.fraction >= 0; clip: true; ProgressLine { fraction: row.fraction } }
            Rectangle {
                visible: row.badge !== ""
                x: 6; y: 6
                width: badgeText.implicitWidth + 12; height: 20; radius: 6
                color: Theme.accent
                Label { id: badgeText; anchors.centerIn: parent; text: row.badge; style: Theme.labelSmall; color: Theme.accentInk }
            }
        }
        Column {
            anchors { left: thumb.right; leftMargin: 14; right: more.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            spacing: 3
            Label { width: parent.width; text: row.title; style: Theme.titleMedium; wrapMode: Text.WordWrap; maximumLineCount: 2 }
            Label { width: parent.width; visible: row.line !== ""; text: row.line; style: Theme.bodySmall; color: Theme.textDim }
            Label { width: parent.width; text: row.meta; style: Theme.labelSmall; color: row.metaAccent ? Theme.accent : Theme.textFaint; topPadding: 2 }
        }
        Item {
            id: more
            // For --tour: the first row's menu.
            objectName: "continueMore"
            anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
            width: row.menu ? 40 : 0
            height: 40
            visible: row.menu
            Rectangle { anchors.fill: parent; radius: 20; color: moreHover.hovered ? "#29FFFFFF" : "transparent" }
            Icon { anchors.centerIn: parent; name: "more"; size: 22; color: Theme.textDim }
            HoverHandler { id: moreHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: menuBox.visible = !menuBox.visible }
        }
        Rectangle {
            id: menuBox
            visible: false
            z: 10
            anchors { right: parent.right; top: parent.top; topMargin: 80 }
            // As wide as the longest item, so no language's text touches the edge.
            width: Math.max(220, menuColumn.widest + 12)
            height: menuColumn.implicitHeight + 12
            radius: 12
            color: Theme.surfaceHigh
            border.color: Theme.outline
            HoverHandler { id: menuHover; onHoveredChanged: if (!hovered) closeMenu.restart() }
            Column {
                id: menuColumn
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 6 }
                readonly property real widest: Math.max(detailsItem.implicitWidth, restItem.visible ? restItem.implicitWidth : 0, watchedItem.implicitWidth, removeItem.implicitWidth)
                MenuItem_ { id: detailsItem; icon: "info"; text: S.t("continue_open_details"); onClicked: { menuBox.visible = false; row.details() } }
                // From a little before where it was left to the end, to watch offline.
                MenuItem_ { id: restItem; visible: row.canDownloadRest; icon: "download"; text: S.t("downloads_rest_action"); onClicked: { menuBox.visible = false; row.downloadRest() } }
                MenuItem_ { id: watchedItem; icon: "check-circle"; text: row.watchedLabel; onClicked: { menuBox.visible = false; row.watched() } }
                MenuItem_ { id: removeItem; icon: "close"; text: S.t("continue_remove"); onClicked: { menuBox.visible = false; row.removed() } }
            }
        }
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor; onHoveredChanged: if (!hovered) closeMenu.restart() }
        // The menu hangs below the row: going down to its last items leaves the row, so it closes
        // only once the pointer is on neither (a moment later, to cross the gap between them).
        Timer { id: closeMenu; interval: 300; onTriggered: if (!hover.hovered && !menuHover.hovered) menuBox.visible = false }
        TapHandler { onTapped: row.clicked() }
    }

    component MenuItem_: Rectangle {
        id: item
        property string icon
        property string text
        signal clicked()
        width: parent ? parent.width : 240
        implicitWidth: itemRow.implicitWidth + 26
        height: 40
        radius: 8
        color: itemHover.hovered ? "#14FFFFFF" : "transparent"
        Row {
            id: itemRow
            anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
            spacing: 10
            Icon { name: item.icon; size: 20; anchors.verticalCenter: parent.verticalCenter }
            Label { text: item.text; style: Theme.bodyMedium; anchors.verticalCenter: parent.verticalCenter }
        }
        HoverHandler { id: itemHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: item.clicked() }
    }
}
