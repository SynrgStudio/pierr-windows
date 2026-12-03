import QtQuick
import Pierr

// My list, with the way to downloads and stats.
Item {
    id: screen
    property string mediaType
    property int tmdbId
    property bool autoplay
    property int season: -1

    readonly property var items: App.watchlist.items
    readonly property var downloads: App.downloads.items

    Item {
        id: header
        x: Theme.gutter
        y: 28
        width: screen.width - 2 * Theme.gutter
        height: 46
        Label { text: S.t("library_title"); style: Theme.headlineMedium; anchors.verticalCenter: parent.verticalCenter }
        Row {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            spacing: 10
            PillButton { text: S.t("stats_title"); icon: "stats"; onClicked: Nav.push("Stats", {}) }
            PillButton {
                readonly property int active: screen.downloads.filter(d => d.active).length
                readonly property int done: screen.downloads.filter(d => d.status === "Done").length
                text: active > 0 ? S.t("library_downloads_count", [active]) : done > 0 ? S.t("library_downloads_count", [done]) : S.t("library_downloads")
                icon: "download"
                onClicked: Nav.push("Downloads", {})
            }
        }
    }

    CenteredMessage {
        visible: screen.items.length === 0
        title: S.t("library_empty_title")
        body: S.t("library_empty_body")
    }

    GridView {
        id: grid
        visible: screen.items.length > 0
        anchors { top: header.bottom; topMargin: 20; left: parent.left; right: parent.right; bottom: parent.bottom }
        leftMargin: Theme.gutter
        rightMargin: Theme.gutter
        bottomMargin: 40
        clip: true
        readonly property int columns: Math.max(1, Math.floor((width - 2 * Theme.gutter + 16) / (168 + 16)))
        cellWidth: (width - 2 * Theme.gutter) / columns
        cellHeight: 252 + 28 + 22
        model: screen.items
        boundsBehavior: Flickable.StopAtBounds
        delegate: Item {
            required property var modelData
            width: grid.cellWidth
            height: grid.cellHeight
            PosterCard {
                item: modelData
                onClicked: Nav.open(modelData)
                onRested: Nav.prefetch(modelData)
            }
        }
        ScrollBar { flickable: grid }
    }
}
