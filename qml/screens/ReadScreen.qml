import QtQuick
import Pierr

// Read: what you were reading, the library from your folders, the sources to read from (every
// server's, with one search across them), and the folders. The servers themselves are a button away.
ScrollPage {
    id: page
    readonly property var series: App.comics.series
    readonly property var continueReading: App.reading.continueReading
    readonly property var folders: App.reading.folders
    readonly property var servers: App.reading.servers
    readonly property var follows: App.reading.follows
    readonly property int columns: Math.max(2, Math.floor((width - 2 * Theme.gutter + 16) / (168 + 16)))
    readonly property real cardWidth: (width - 2 * Theme.gutter - 16 * (columns - 1)) / columns
    readonly property string engine: App.suwayomi.state
    readonly property bool engineBusy: engine === "downloading" || engine === "starting" || engine === "failed"

    column.spacing: 22

    // New files in the folders and extensions installed meanwhile show up when the tab is opened.
    Component.onCompleted: refresh()
    onVisibleChanged: if (visible) refresh()
    function refresh() {
        App.checkChaptersIfStale()
        if (folders.length > 0) App.comics.rescan()
        // The Suwayomi on this computer starts when its sources may be needed.
        if (servers.some(s => s.id === "local")) App.suwayomi.start()
        if (sources) sources.reload()
    }
    // A Suwayomi that just started: its sources.
    onEngineChanged: if (engine === "running" && sources) sources.reload()
    onServersChanged: if (sources) sources.reload()

    // For --tour: the add-server dialog with a choice made.
    function showServerDialogForTour(kind) { serverDialog.open(kind) }
    function closeServerDialogForTour() { serverDialog.shown = false }

    Item { width: 1; height: 6 }

    Item {
        x: Theme.gutter
        width: page.width - 2 * Theme.gutter
        height: 46
        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 14
            Label { text: S.t("reader_title"); style: Theme.headlineMedium; anchors.verticalCenter: parent.verticalCenter }
            Spinner { visible: App.comics.scanning; running: visible; width: 20; height: 20; anchors.verticalCenter: parent.verticalCenter }
        }
        Row {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            spacing: 10
            // Extensions to install, on the Suwayomi here (or the first one there is).
            PillButton {
                readonly property var target: page.servers.find(s => s.id === "local") || page.servers.find(s => s.kind === "suwayomi")
                visible: !!target
                text: S.t("reader_add_sources")
                icon: "tune"
                onClicked: Nav.push("Extensions", { serverId: target.id })
            }
            PillButton {
                visible: page.servers.length > 0
                text: S.t("reader_view_servers", [page.servers.length])
                icon: "cloud"
                onClicked: Nav.push("Servers", {})
            }
            PillButton { text: S.t("reader_add_server"); icon: "add"; onClicked: serverDialog.open() }
            PillButton { text: S.t("reader_add_folder"); icon: "folder"; onClicked: App.reading.chooseFolder() }
        }
    }

    // Suwayomi on this computer, while it downloads, starts or fails.
    Rectangle {
        visible: page.engineBusy
        x: Theme.gutter
        width: Math.min(page.width - 2 * Theme.gutter, 620)
        height: 80
        radius: 14
        color: Theme.surface
        border.color: page.engine === "failed" ? Theme.warn : Theme.outline
        Row {
            anchors { left: parent.left; leftMargin: 16; right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 14
            Spinner { visible: page.engine !== "failed"; running: visible; width: 24; height: 24; anchors.verticalCenter: parent.verticalCenter }
            Icon { visible: page.engine === "failed"; name: "warning"; color: Theme.warn; anchors.verticalCenter: parent.verticalCenter }
            Column {
                width: parent.width - 160
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                Label { width: parent.width; text: S.t("reader_server_local"); style: Theme.titleSmall }
                Label {
                    width: parent.width
                    text: page.engine === "downloading" ? S.t("reader_local_downloading", [Math.round(App.suwayomi.progress * 100)])
                        : page.engine === "starting" ? S.t("reader_local_starting")
                        : S.t("reader_local_failed", [App.suwayomi.message])
                    style: Theme.bodySmall
                    color: page.engine === "failed" ? Theme.warn : Theme.textDim
                    elide: Text.ElideRight
                }
                Rectangle {
                    visible: page.engine === "downloading"
                    width: parent.width
                    height: 4
                    radius: 2
                    color: "#40FFFFFF"
                    Rectangle { width: parent.width * App.suwayomi.progress; height: parent.height; radius: 2; color: Theme.accent }
                }
            }
            PillButton {
                visible: page.engine === "failed"
                anchors.verticalCenter: parent.verticalCenter
                text: S.t("common_retry")
                onClicked: App.suwayomi.retry()
            }
        }
    }

    Item {
        visible: page.folders.length === 0 && page.servers.length === 0 && page.continueReading.length === 0 && !page.engineBusy
        width: page.width
        height: Math.max(420, page.height - 120)
        CenteredMessage {
            title: S.t("reader_empty_title")
            body: S.t("reader_empty_body") + "\n\n" + S.t("reader_servers_hint")
        }
    }

    Column {
        visible: page.continueReading.length > 0
        width: page.width
        spacing: 14
        SectionTitle { text: S.t("reader_continue") }
        HRow {
            rowHeight: 150 * 1.5 + 58
            arrowCenter: 112
            model: page.continueReading
            delegate: ComicCard {
                required property var modelData
                cardWidth: 150
                cover: modelData.cover
                title: modelData.seriesTitle
                subtitle: modelData.read ? modelData.title + " · " + S.t("reader_read_badge")
                                         : modelData.title + " · " + S.t("reader_pages_short", [modelData.page + 1, modelData.pages])
                fraction: modelData.pages > 0 ? (modelData.read ? 1 : (modelData.page + 1) / modelData.pages) : -1
                removable: true
                onClicked: {
                    // A finished chapter: its series, to pick the next one.
                    if (modelData.read && App.comics.seriesOf(modelData.series).key) Nav.push("Series", { seriesKey: modelData.series })
                    else Nav.read(App.comics.resumeRequest(modelData))
                }
                onRemoved: App.reading.dismiss(modelData.series)
            }
        }
    }

    // The series followed on servers, the ones with new chapters first.
    Column {
        visible: page.follows.length > 0
        width: page.width
        spacing: 14
        SectionTitle { text: S.t("reader_following_title") }
        HRow {
            rowHeight: 150 * 1.5 + 58
            arrowCenter: 112
            model: page.follows
            delegate: ComicCard {
                required property var modelData
                cardWidth: 150
                cover: modelData.cover
                title: modelData.title
                subtitle: modelData.serverName
                badge: modelData.fresh > 0 ? S.p("reader_new_count", modelData.fresh, [modelData.fresh]) : ""
                onClicked: Nav.push("Opds", { serverId: modelData.serverId, url: modelData.url })
            }
        }
    }

    Column {
        visible: page.series.length > 0
        width: page.width
        spacing: 14
        SectionTitle { text: S.t("reader_library") }
        Flow {
            x: Theme.gutter
            width: page.width - 2 * Theme.gutter
            spacing: 16
            Repeater {
                model: page.series
                delegate: ComicCard {
                    required property var modelData
                    cardWidth: page.cardWidth
                    cover: modelData.cover
                    title: modelData.title
                    subtitle: S.p("reader_chapters", modelData.count, [modelData.count])
                    onClicked: Nav.push("Series", { seriesKey: modelData.key })
                }
            }
        }
    }

    // Every server's sources, and one search across them.
    Column {
        visible: page.servers.length > 0 && (sources.hasSources || sources.loading)
        width: page.width
        spacing: 14
        SectionTitle { text: S.t("reader_explore") }
        SourcesPanel {
            id: sources
            width: page.width
        }
    }

    Column {
        visible: page.folders.length > 0
        x: Theme.gutter
        width: page.width - 2 * Theme.gutter
        spacing: 10
        Item { width: 1; height: 8 }
        Label { text: S.t("reader_folders"); style: Theme.titleMedium }
        Label { width: parent.width; text: S.t("reader_folders_hint"); style: Theme.bodySmall; color: Theme.textDim; wrapMode: Text.WordWrap }
        Repeater {
            model: page.folders
            delegate: Rectangle {
                required property string modelData
                width: Math.min(parent.width, 760)
                height: 52
                radius: 12
                color: Theme.surface
                border.color: Theme.outline
                Row {
                    anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
                    spacing: 12
                    Icon { name: "folder"; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                    Label {
                        width: Math.min(560, implicitWidth)
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData
                        style: Theme.bodyMedium
                        elide: Text.ElideMiddle
                    }
                }
                Row {
                    anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    spacing: 4
                    RoundIconButton { icon: "open"; onClicked: App.openUrl("file:///" + modelData.replace(/\\/g, "/")) }
                    RoundIconButton { icon: "close"; tooltip: S.t("common_remove"); onClicked: App.reading.removeFolder(modelData) }
                }
            }
        }
    }

    AddServerDialog { id: serverDialog; parent: page }
}
