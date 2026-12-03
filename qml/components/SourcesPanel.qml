import QtQuick
import Pierr

// Sources to read from: a search across all of them, and a tile for each. [serverId] narrows it to one
// Suwayomi server; empty, it gathers every Suwayomi's sources and the OPDS catalogs too.
Column {
    id: panel
    property string serverId: ""
    property real pageWidth: width
    readonly property bool loading: src.loading
    readonly property string error: src.error
    readonly property var catalogs: serverId === "" ? App.reading.servers.filter(s => s.kind !== "suwayomi") : []
    readonly property bool hasSources: src.sources.length > 0 || catalogs.length > 0
    readonly property var found: src.results.filter(r => r.series.length > 0 || r.loading)
    readonly property var empty: src.results.filter(r => r.series.length === 0 && !r.loading && !r.error)
    readonly property var failed: src.results.filter(r => r.series.length === 0 && !r.loading && !!r.error)
    readonly property int columns: Math.max(2, Math.floor((pageWidth - 2 * Theme.gutter + 12) / (220 + 12)))
    readonly property real tileWidth: (pageWidth - 2 * Theme.gutter - 12 * (columns - 1)) / columns

    function reload() { src.load(serverId) }

    spacing: 16

    SourcesModel {
        id: src
        Component.onCompleted: load(panel.serverId)
    }

    Row {
        x: Theme.gutter
        spacing: 10
        visible: src.sources.length > 0
        TextBox {
            id: searchBox
            width: Math.min(panel.pageWidth - 2 * Theme.gutter - 60, 720)
            icon: "search"
            placeholder: S.t("reader_search_all")
            onAccepted: src.search(text)
        }
        RoundIconButton {
            visible: src.query !== ""
            anchors.verticalCenter: parent.verticalCenter
            icon: "close"
            onClicked: { searchBox.text = ""; src.clearSearch() }
        }
    }

    Item {
        visible: src.loading && src.sources.length === 0
        width: panel.pageWidth
        height: 60
        Spinner { anchors.centerIn: parent; running: parent.visible; width: 28; height: 28 }
    }

    // The sources, and the catalogs.
    Flow {
        visible: src.query === "" && panel.hasSources
        x: Theme.gutter
        width: panel.pageWidth - 2 * Theme.gutter
        spacing: 12
        Repeater {
            model: src.sources
            delegate: SourceTile {
                required property var modelData
                icon: modelData.icon
                title: modelData.name
                detail: modelData.lang
                onClicked: Nav.push("Opds", { serverId: modelData.server, url: modelData.catalog })
            }
        }
        Repeater {
            model: panel.catalogs
            delegate: SourceTile {
                required property var modelData
                fallbackIcon: "cloud"
                title: modelData.name
                detail: modelData.url
                onClicked: Nav.push("Opds", { serverId: modelData.id })
            }
        }
    }

    // A search: what each source found, as it answers.
    Repeater {
        model: src.query !== "" ? panel.found : []
        delegate: Column {
            id: section
            required property var modelData
            width: panel.pageWidth
            spacing: 10
            Row {
                x: Theme.gutter
                spacing: 10
                RoundImage { width: 26; height: 26; radius: 6; source: section.modelData.icon; anchors.verticalCenter: parent.verticalCenter }
                Label { text: section.modelData.name; style: Theme.titleMedium; anchors.verticalCenter: parent.verticalCenter }
                Spinner { visible: section.modelData.loading; running: visible; width: 18; height: 18; anchors.verticalCenter: parent.verticalCenter }
            }
            HRow {
                visible: section.modelData.series.length > 0
                rowHeight: 140 * 1.5 + 58
                arrowCenter: 105
                model: section.modelData.series
                delegate: ComicCard {
                    required property var modelData
                    cardWidth: 140
                    cover: modelData.cover
                    title: modelData.title
                    onClicked: Nav.push("Opds", { serverId: section.modelData.server, url: modelData.navigation })
                }
            }
        }
    }
    Label {
        visible: src.query !== "" && panel.failed.length > 0
        x: Theme.gutter
        width: panel.pageWidth - 2 * Theme.gutter
        text: S.t("reader_failed_in", [panel.failed.map(r => r.name).join(", ")])
        style: Theme.bodySmall
        color: Theme.warn
        wrapMode: Text.WordWrap
    }
    Label {
        visible: src.query !== "" && panel.empty.length > 0
        x: Theme.gutter
        width: panel.pageWidth - 2 * Theme.gutter
        text: S.t("reader_no_results_in", [panel.empty.map(r => r.name).join(", ")])
        style: Theme.bodySmall
        color: Theme.textFaint
        wrapMode: Text.WordWrap
    }

    component SourceTile: Rectangle {
        id: tile
        property string icon
        property string fallbackIcon
        property string title
        property string detail
        signal clicked()
        width: panel.tileWidth
        height: 72
        radius: 14
        color: tileHover.hovered ? Theme.surfaceHigh : Theme.surface
        border.color: tileHover.hovered ? Theme.accent : Theme.outline
        Row {
            anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
            spacing: 12
            Item {
                width: 40; height: 40
                anchors.verticalCenter: parent.verticalCenter
                RoundImage { anchors.fill: parent; radius: 10; visible: tile.icon !== ""; source: tile.icon }
                Icon { anchors.centerIn: parent; visible: tile.icon === ""; name: tile.fallbackIcon || "book"; color: Theme.accent }
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                Label { width: tile.width - 90; text: tile.title; style: Theme.titleSmall; elide: Text.ElideRight }
                Label { width: tile.width - 90; text: tile.detail; style: Theme.bodySmall; color: Theme.textFaint; elide: Text.ElideMiddle }
            }
        }
        HoverHandler { id: tileHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: tile.clicked() }
    }
}
