import QtQuick
import Pierr

// A page of a catalog server (OPDS): folders to go into and books to read; a search opens its
// results as a page of their own.
Item {
    id: screen
    property string serverId
    property string url
    property string searchText

    readonly property var server: App.reading.servers.find(s => s.id === serverId) || ({})
    // Folders without a picture are rows; with one (a series), cards like the books.
    readonly property var folders: catalog.entries.filter(e => !e.book && !e.hasCover)
    readonly property var series: catalog.entries.filter(e => !e.book && e.hasCover)
    readonly property var books: catalog.entries.map((e, i) => Object.assign({ index: i }, e)).filter(e => e.book)
    readonly property int columns: Math.max(2, Math.floor((width - 2 * Theme.gutter + 16) / (168 + 16)))
    readonly property real cardWidth: (width - 2 * Theme.gutter - 16 * (columns - 1)) / columns

    function scrollTo(y) { page.scrollTo(y, false) }
    // For --tour: opens the [n]th book.
    function readForTour(n) { Nav.read(catalog.readRequest(books[n].index)) }
    function followForTour() { if (catalog.isSeries && !catalog.followed) catalog.toggleFollow() }

    // Chapters read elsewhere (AniList) show as read here.
    property bool pulled: false
    Connections {
        target: catalog
        function onChanged() {
            if (screen.pulled || !catalog.isSeries || catalog.loading || !App.tracking.connected) return
            screen.pulled = true
            App.tracking.pull(catalog.seriesKey, catalog.chapters())
        }
    }
    TrackDialog { id: trackDialog; parent: screen; seriesKey: catalog.seriesKey; seriesTitle: catalog.title }

    OpdsModel {
        id: catalog
        Component.onCompleted: open(screen.serverId, screen.url)
        onSearchReady: (url, text) => Nav.push("Opds", { serverId: screen.serverId, url: url, searchText: text })
    }

    ScrollPage {
        id: page
        anchors.fill: parent
        column.spacing: 20
        // The next page when the list gets near its end, or doesn't fill the screen.
        function more() { if (catalog.canLoadMore && contentY + height > contentHeight - 600) catalog.loadMore() }
        onContentYChanged: more()
        onContentHeightChanged: Qt.callLater(more)
        onHeightChanged: Qt.callLater(more)

        Item { width: 1; height: 8 }

        Item {
            x: 24
            width: page.width - 24 - Theme.gutter
            height: 46
            RoundIconButton { id: back; icon: "back"; onClicked: Nav.back(); anchors.verticalCenter: parent.verticalCenter }
            Column {
                anchors { left: back.right; leftMargin: 16; right: anilist.visible ? anilist.left : follow.visible ? follow.left : search.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                Label {
                    width: parent.width
                    text: screen.searchText !== "" ? "“" + screen.searchText + "”" : (catalog.title || screen.server.name || "")
                    style: Theme.headlineSmall
                    elide: Text.ElideRight
                }
                Label { width: parent.width; text: screen.server.name || ""; style: Theme.bodySmall; color: Theme.textFaint; elide: Text.ElideRight }
            }
            PillButton {
                id: anilist
                visible: catalog.isSeries && App.tracking.connected
                anchors { right: follow.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                readonly property var track: { App.tracking.user; App.reading.continueReading; return App.tracking.trackOf(catalog.seriesKey) }
                text: track.mediaId ? S.t("tracking_progress", [track.progress]) : S.t("tracking_button")
                icon: track.mediaId ? "check" : "link"
                onClicked: trackDialog.open()
            }
            PillButton {
                id: follow
                visible: catalog.isSeries
                anchors { right: search.visible ? search.left : parent.right; rightMargin: search.visible ? 12 : 0; verticalCenter: parent.verticalCenter }
                text: S.t(catalog.followed ? "reader_following" : "reader_follow")
                icon: catalog.followed ? "bookmark-added" : "bookmark-add"
                primary: !catalog.followed
                onClicked: catalog.toggleFollow()
            }
            TextBox {
                id: search
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                width: Math.min(360, parent.width * 0.4)
                visible: catalog.canSearch
                icon: "search"
                placeholder: S.t("reader_search_hint")
                onAccepted: catalog.search(text)
            }
        }

        // Loading: how long so far, and after a while, that sites can be slow.
        Item {
            id: waiting
            visible: catalog.loading && catalog.entries.length === 0
            width: page.width
            height: 300
            property int seconds: 0
            Timer {
                interval: 1000
                repeat: true
                running: waiting.visible
                triggeredOnStart: true
                onTriggered: waiting.seconds = Math.floor((Date.now() - catalog.loadingSince) / 1000)
            }
            Column {
                anchors.centerIn: parent
                width: Math.min(460, parent.width - 64)
                spacing: 14
                Spinner { anchors.horizontalCenter: parent.horizontalCenter; running: waiting.visible }
                Label {
                    width: parent.width
                    visible: waiting.seconds >= 2
                    text: S.t(catalog.fromSource ? "reader_loading_source" : "reader_loading", [waiting.seconds])
                    style: Theme.bodyMedium
                    color: Theme.textDim
                    horizontalAlignment: Text.AlignHCenter
                }
                Label {
                    width: parent.width
                    visible: waiting.seconds >= 10
                    text: S.t("reader_loading_slow")
                    style: Theme.bodySmall
                    color: Theme.textFaint
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
            }
        }

        // An error, in words a person can act on; the technical text small underneath.
        Item {
            visible: catalog.error !== ""
            width: page.width
            height: 320
            Column {
                anchors.centerIn: parent
                width: Math.min(520, parent.width - 64)
                spacing: 10
                Label {
                    width: parent.width
                    text: catalog.error === "auth" ? S.t("reader_server_error_auth")
                        : catalog.error === "source" ? S.t("reader_error_source_title")
                        : catalog.error === "timeout" ? S.t("reader_error_timeout_title")
                        : catalog.error === "offline" ? S.t("reader_error_offline_title")
                        : S.t("reader_error_server_title")
                    style: Theme.titleLarge
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
                Label {
                    width: parent.width
                    text: catalog.error === "source" ? S.t("reader_error_source_body")
                        : catalog.error === "timeout" ? S.t("reader_error_timeout_body")
                        : catalog.error === "offline" ? S.t("reader_error_offline_body") : ""
                    visible: text !== ""
                    style: Theme.bodyMedium
                    color: Theme.textDim
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
                Item { width: 1; height: 6 }
                PillButton { anchors.horizontalCenter: parent.horizontalCenter; primary: true; text: S.t("common_retry"); onClicked: catalog.reload() }
                Item { width: 1; height: 6 }
                Label {
                    width: parent.width
                    text: catalog.errorDetail
                    visible: text !== ""
                    style: Theme.bodySmall
                    color: Theme.textFaint
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WrapAnywhere
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }
            }
        }

        Item {
            visible: !catalog.loading && catalog.error === "" && catalog.entries.length === 0
            width: page.width
            height: 240
            CenteredMessage { title: S.t("reader_server_empty") }
        }

        // Folders of the catalog.
        Column {
            visible: screen.folders.length > 0
            x: Theme.gutter
            width: page.width - 2 * Theme.gutter
            spacing: 8
            Repeater {
                model: screen.folders
                delegate: Rectangle {
                    id: folderRow
                    required property var modelData
                    width: parent.width
                    height: 60
                    radius: 12
                    color: folderHover.hovered ? Theme.surfaceHigh : Theme.surface
                    border.color: Theme.outline
                    Row {
                        anchors { left: parent.left; leftMargin: 18; verticalCenter: parent.verticalCenter }
                        spacing: 14
                        Icon { name: "folder"; color: Theme.accent; size: 22; anchors.verticalCenter: parent.verticalCenter }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            Label { width: folderRow.width - 120; text: folderRow.modelData.title; style: Theme.titleSmall; elide: Text.ElideRight }
                            Label {
                                width: folderRow.width - 120
                                visible: text !== ""
                                text: folderRow.modelData.summary.replace(/<[^>]*>/g, "")
                                style: Theme.bodySmall
                                color: Theme.textFaint
                                elide: Text.ElideRight
                            }
                        }
                    }
                    Icon {
                        anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                        name: "chevron-right"
                        color: Theme.textFaint
                    }
                    HoverHandler { id: folderHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: if (folderRow.modelData.navigation) Nav.push("Opds", { serverId: screen.serverId, url: folderRow.modelData.navigation }) }
                }
            }
        }

        // Series (a source's catalog, search results).
        Flow {
            visible: screen.series.length > 0
            x: Theme.gutter
            width: page.width - 2 * Theme.gutter
            spacing: 16
            Repeater {
                model: screen.series
                delegate: ComicCard {
                    required property var modelData
                    cardWidth: screen.cardWidth
                    cover: modelData.cover
                    title: modelData.title
                    subtitle: modelData.author || ""
                    onClicked: Nav.push("Opds", { serverId: screen.serverId, url: modelData.navigation })
                }
            }
        }

        // Books.
        Flow {
            visible: screen.books.length > 0
            x: Theme.gutter
            width: page.width - 2 * Theme.gutter
            spacing: 16
            Repeater {
                model: screen.books
                delegate: ComicCard {
                    required property var modelData
                    cardWidth: screen.cardWidth
                    cover: modelData.cover
                    title: modelData.title
                    subtitle: modelData.author || ""
                    opacity: modelData.readable ? 1 : 0.5
                    onClicked: {
                        if (!modelData.readable) { Nav.toast(S.t("reader_unsupported")); return }
                        Nav.read(catalog.readRequest(modelData.index))
                    }
                }
            }
        }

        Item {
            visible: catalog.loading && catalog.entries.length > 0
            width: page.width
            height: 80
            Spinner { anchors.centerIn: parent; running: parent.visible; width: 32; height: 32 }
        }
    }
}
