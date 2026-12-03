import QtQuick
import Pierr

// A series from the library: its chapters, where you are in them, and how it reads.
ScrollPage {
    id: page
    property string seriesKey

    // Both read again when the library or the reading progress changes.
    readonly property var series: { App.comics.series; return App.comics.seriesOf(seriesKey) }
    readonly property var books: series.books || []
    readonly property var progress: {
        App.reading.continueReading
        const out = {}
        for (const b of books) out[b.key] = App.reading.progressOf(b.key)
        return out
    }
    readonly property string mode: { App.reading.continueReading; return App.reading.modeOf(seriesKey) || "auto" }
    // The chapter to carry on with: the one last opened if unfinished, else the one after it.
    readonly property int resumeIndex: {
        let newest = -1, at = 0
        for (let i = 0; i < books.length; ++i) {
            const p = progress[books[i].key]
            if (p && p.updatedAt > at) { at = p.updatedAt; newest = i }
        }
        if (newest < 0) return 0
        return progress[books[newest].key].read ? Math.min(newest + 1, books.length - 1) : newest
    }
    readonly property bool started: books.some(b => progress[b.key] && progress[b.key].updatedAt > 0)

    function openAt(index) { Nav.read(App.comics.readRequest(seriesKey, index)) }
    readonly property var track: { App.tracking.user; App.reading.continueReading; return App.tracking.trackOf(seriesKey) }
    // Chapters read elsewhere (AniList) show as read here.
    Component.onCompleted: if (App.tracking.connected) App.tracking.pull(seriesKey, books)
    TrackDialog { id: trackDialog; parent: page; seriesKey: page.seriesKey; seriesTitle: page.series.title || "" }

    column.spacing: 26

    Item { width: 1; height: 8 }

    RoundIconButton { x: 24; icon: "back"; onClicked: Nav.back() }

    Row {
        x: Theme.gutter
        width: page.width - 2 * Theme.gutter
        spacing: 28
        RoundImage {
            width: 200
            height: 300
            source: page.series.cover || ""
        }
        Column {
            width: parent.width - 228
            spacing: 12
            Label { width: parent.width; text: page.series.title || ""; style: Theme.displaySmall; wrapMode: Text.WordWrap }
            Label { text: S.p("reader_chapters", page.books.length, [page.books.length]); style: Theme.bodyMedium; color: Theme.textDim }
            Row {
                visible: !!page.series.folder
                spacing: 8
                Label { width: Math.min(implicitWidth, 520); text: page.series.folder || ""; style: Theme.bodySmall; color: Theme.textFaint; elide: Text.ElideMiddle; anchors.verticalCenter: parent.verticalCenter }
                RoundIconButton { size: 32; icon: "open"; onClicked: App.openUrl("file:///" + page.series.folder.replace(/\\/g, "/")) }
            }
            Item { width: 1; height: 4 }
            Row {
                spacing: 8
                PillButton {
                    visible: page.books.length > 0
                    primary: true
                    icon: "book"
                    text: page.started ? S.t("reader_continue_chapter", [page.books[page.resumeIndex].title]) : S.t("reader_start")
                    onClicked: page.openAt(page.resumeIndex)
                }
                PillButton {
                    visible: App.tracking.connected
                    text: page.track.mediaId ? S.t("tracking_progress", [page.track.progress]) : S.t("tracking_button")
                    icon: page.track.mediaId ? "check" : "link"
                    onClicked: trackDialog.open()
                }
            }
            Item { width: 1; height: 6 }
            Label { text: S.t("reader_mode"); style: Theme.titleSmall }
            Flow {
                width: parent.width
                spacing: 8
                Repeater {
                    model: [["auto", "reader_mode_auto"], ["vertical", "reader_mode_vertical"], ["ltr", "reader_mode_ltr"], ["rtl", "reader_mode_rtl"], ["double", "reader_mode_double"]]
                    delegate: Chip {
                        required property var modelData
                        text: S.t(modelData[1])
                        active: page.mode === modelData[0]
                        onClicked: App.reading.setMode(page.seriesKey, modelData[0])
                    }
                }
            }
            Label { width: Math.min(parent.width, 560); text: S.t("reader_mode_hint"); style: Theme.bodySmall; color: Theme.textFaint; wrapMode: Text.WordWrap }
        }
    }

    Column {
        x: Theme.gutter
        width: page.width - 2 * Theme.gutter
        spacing: 8
        Label { text: S.t("reader_chapters_title"); style: Theme.titleLarge }
        Item { width: 1; height: 4 }
        Repeater {
            model: page.books
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property var p: page.progress[modelData.key] || ({})
                readonly property bool read: !!p.read
                width: parent.width
                height: 60
                radius: 12
                color: hover.hovered ? Theme.surfaceHigh : Theme.surface
                border.color: index === page.resumeIndex && page.started ? Theme.accent : Theme.outline
                Row {
                    anchors { left: parent.left; leftMargin: 18; verticalCenter: parent.verticalCenter }
                    spacing: 14
                    Icon { name: row.read ? "check-circle" : "book"; color: row.read ? Theme.accent : Theme.textFaint; size: 20; anchors.verticalCenter: parent.verticalCenter }
                    Label {
                        width: row.width - 260
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.modelData.title
                        style: Theme.titleSmall
                        color: row.read ? Theme.textDim : Theme.text
                        elide: Text.ElideRight
                    }
                }
                Row {
                    anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                    spacing: 12
                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.read ? S.t("reader_read_badge") : row.p.pages > 0 ? S.t("reader_page_of", [row.p.page + 1, row.p.pages]) : ""
                        style: Theme.bodySmall
                        color: Theme.textFaint
                    }
                    RoundIconButton {
                        size: 36
                        icon: row.read ? "replay" : "check"
                        tooltip: S.t(row.read ? "reader_mark_unread" : "reader_mark_read")
                        onClicked: App.reading.setRead(row.modelData, !row.read)
                    }
                }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: page.openAt(row.index) }
            }
        }
    }
}
