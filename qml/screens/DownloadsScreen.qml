import QtQuick
import Pierr

// Downloads: what is downloading or done, with pause, resume, delete, and the folder they're in.
Item {
    id: screen
    property string mediaType
    property int tmdbId
    property bool autoplay
    property int season: -1

    readonly property var items: App.downloads.items
    readonly property var speed: App.downloads.speed

    Row {
        id: header
        x: 20
        y: 18
        width: screen.width - 20 - Theme.gutter
        spacing: 14
        RoundIconButton { icon: "back"; onClicked: Nav.back(); anchors.verticalCenter: parent.verticalCenter }
        Column {
            width: parent.width - 56 - openFolder.width - 28
            anchors.verticalCenter: parent.verticalCenter
            Label { text: S.t("downloads_title"); style: Theme.headlineMedium }
            Label {
                text: S.t("downloads_storage", [App.downloads.formatBytes(App.downloads.usedBytes), App.downloads.formatBytes(App.downloads.freeBytes())])
                style: Theme.bodySmall
                color: Theme.textDim
            }
        }
        PillButton { id: openFolder; text: S.t("desktop_open_folder"); icon: "folder"; onClicked: App.downloads.openFolder(); anchors.verticalCenter: parent.verticalCenter }
    }

    CenteredMessage {
        visible: screen.items.length === 0
        title: S.t("downloads_empty_title")
        body: S.t("desktop_downloads_empty")
    }

    ScrollPage {
        visible: screen.items.length > 0
        anchors { top: header.bottom; topMargin: 18; left: parent.left; right: parent.right; bottom: parent.bottom }
        column.spacing: 10
        Repeater {
            model: screen.items
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool done: modelData.status === "Done"
                x: Theme.gutter
                width: Math.min(1100, screen.width - 2 * Theme.gutter)
                height: 117
                radius: 14
                z: menuBox.visible ? 10 : 0
                color: hover.hovered ? Theme.surface : "transparent"

                Item {
                    id: thumb
                    x: 8; y: 8
                    width: 180; height: 101
                    RoundImage {
                        anchors.fill: parent
                        radius: 10
                        source: row.modelData.still ? Theme.img(row.modelData.still, "w300") : row.modelData.backdrop ? Theme.img(row.modelData.backdrop, "w300") : Theme.img(row.modelData.poster, "w342")
                    }
                    Rectangle {
                        visible: row.done && hover.hovered
                        anchors.centerIn: parent
                        width: 40; height: 40; radius: 20
                        color: Theme.accent
                        Icon { anchors.centerIn: parent; name: "play"; size: 22; color: Theme.accentInk }
                    }
                    Item { anchors.fill: parent; visible: !row.done; clip: true; ProgressLine { fraction: row.modelData.fraction } }
                }
                Column {
                    anchors { left: thumb.right; leftMargin: 14; right: more.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    spacing: 3
                    Label { width: parent.width; text: row.modelData.title; style: Theme.titleMedium }
                    Label {
                        width: parent.width
                        visible: row.modelData.season !== undefined && row.modelData.season !== null
                        text: visible ? S.t("downloads_episode_label", [row.modelData.season, row.modelData.episode]) + (row.modelData.episodeTitle ? " — " + row.modelData.episodeTitle : "") : ""
                        style: Theme.bodySmall
                        color: Theme.textDim
                    }
                    Label {
                        width: parent.width
                        topPadding: 3
                        // Depends on the speeds too, which change every second.
                        text: (screen.speed, App.downloads.statusLine(row.modelData))
                        style: Theme.labelMedium
                        color: row.modelData.status === "Failed" ? Theme.warn : row.modelData.status === "Downloading" ? Theme.accent : Theme.textFaint
                    }
                }
                Item {
                    id: more
                    objectName: "downloadMore"
                    anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                    width: 40; height: 40
                    Rectangle { anchors.fill: parent; radius: 20; color: moreHover.hovered ? "#29FFFFFF" : "transparent" }
                    Icon { anchors.centerIn: parent; name: "more"; size: 22; color: Theme.textDim }
                    HoverHandler { id: moreHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: menuBox.visible = !menuBox.visible }
                }
                Rectangle {
                    id: menuBox
                    visible: false
                    anchors { right: parent.right; top: parent.top; topMargin: 70 }
                    // As wide as the longest entry, so no language's text touches the edge.
                    width: Math.max(200, menuColumn.widest + 12)
                    height: menuColumn.implicitHeight + 12
                    radius: 12
                    color: Theme.surfaceHigh
                    border.color: Theme.outline
                    HoverHandler { id: menuHover; onHoveredChanged: if (!hovered) closeMenu.restart() }
                    Column {
                        id: menuColumn
                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 6 }
                        readonly property real widest: Math.max(pauseEntry.visible ? pauseEntry.implicitWidth : 0, resumeEntry.visible ? resumeEntry.implicitWidth : 0, removeEntry.implicitWidth)
                        MenuEntry {
                            id: pauseEntry
                            visible: row.modelData.active
                            text: S.t("downloads_pause")
                            onClicked: { menuBox.visible = false; App.downloads.pause(row.modelData.id) }
                        }
                        MenuEntry {
                            id: resumeEntry
                            visible: row.modelData.status === "Paused" || row.modelData.status === "Failed"
                            text: S.t(row.modelData.status === "Failed" ? "common_retry" : "downloads_resume")
                            onClicked: { menuBox.visible = false; App.downloads.resume(row.modelData.id) }
                        }
                        MenuEntry {
                            id: removeEntry
                            text: S.t(row.done ? "downloads_delete" : "downloads_cancel")
                            onClicked: { menuBox.visible = false; App.downloads.remove(row.modelData.id) }
                        }
                    }
                }
                HoverHandler { id: hover; cursorShape: row.done ? Qt.PointingHandCursor : Qt.ArrowCursor; onHoveredChanged: if (!hovered) closeMenu.restart() }
                // The menu hangs below the row: going down to its last items leaves the row, so it closes
                // only once the pointer is on neither (a moment later, to cross the gap between them).
                Timer { id: closeMenu; interval: 300; onTriggered: if (!hover.hovered && !menuHover.hovered) menuBox.visible = false }
                TapHandler { enabled: row.done; onTapped: Nav.play(App.downloads.playback(row.modelData)) }
            }
        }
    }

    component MenuEntry: Rectangle {
        id: entry
        property string text
        signal clicked()
        width: parent ? parent.width : 200
        implicitWidth: entryLabel.implicitWidth + 28
        height: visible ? 40 : 0
        radius: 8
        color: entryHover.hovered ? "#14FFFFFF" : "transparent"
        Label { id: entryLabel; anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter } text: entry.text; style: Theme.bodyMedium }
        HoverHandler { id: entryHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: entry.clicked() }
    }
}
