import QtQuick
import QtQuick.Window
import Pierr

// The reader, over the whole window: a long strip read top to bottom (webtoons), or pages one or
// two at a time (comics; manga right to left). The controls fade out while reading.
Rectangle {
    id: root
    property var request
    property bool fullscreen: false
    signal closed()
    signal toggleFullscreen()

    readonly property real dpr: Screen.devicePixelRatio
    readonly property string mode: book.mode
    readonly property bool paged: mode === "ltr" || mode === "rtl" || mode === "double"
    property real lastMove: Date.now()
    property real now: Date.now()
    readonly property bool controlsShown: book.count === 0 || book.error !== "" || now - lastMove < 2200 || atChapterEnd

    property bool atChapterEnd: false
    // The page to come back to after a change of mode (-1: none), and how far into it.
    property int keepPage: -1
    property real keepOffset: 0
    function changeMode(m) {
        if (book.count > 0) { keepPage = book.page; keepOffset = 0 }
        book.setMode(m)
    }

    color: "#000000"
    focus: true

    ReaderModel {
        id: book
        Component.onCompleted: open(root.request)
        onChapterChanged: root.atChapterEnd = false
    }

    function close() {
        book.finish()
        root.closed()
    }
    function nextChapter() { if (book.chapterIndex + 1 < book.chapterCount) book.openChapter(book.chapterIndex + 1) }
    function prevChapter() { if (book.chapterIndex > 0) book.openChapter(book.chapterIndex - 1) }
    function poke() { lastMove = Date.now() }

    Timer { interval: 400; running: true; repeat: true; onTriggered: root.now = Date.now() }

    Loader {
        id: view
        anchors.fill: parent
        sourceComponent: root.mode === "vertical" ? stripView : root.paged ? pagedView : null
    }

    // --- A long strip, top to bottom ------------------------------------------------------------
    Component {
        id: stripView
        ScrollPage {
            id: strip
            readonly property real colWidth: Math.min(width, App.reading.columnWidth)
            readonly property int decodeWidth: Math.round(colWidth * root.dpr)
            property bool restored: false
            bottomPadding: 0
            wheelZoom: true
            onZoom: notches => App.reading.columnWidth = App.reading.columnWidth + Math.round(notches * 60)

            function pageItem(i) { return pages.itemAt(i) }
            /** The page at the top of the screen, how far into it, and whether the end is in view. */
            function report() {
                if (book.count === 0) return
                const y = contentY
                let i = 0
                for (; i < book.count - 1; ++i) {
                    const it = pageItem(i)
                    if (it && it.y + it.height > y) break
                }
                const it = pageItem(i)
                const offset = it && it.height > 0 ? Math.max(0, (y - it.y) / it.height) : 0
                const atEnd = contentY + height >= contentHeight - 4 && book.readyCount === book.count
                root.atChapterEnd = atEnd
                book.setPosition(i, offset, atEnd)
            }
            function restore() {
                if (restored || book.count === 0) return
                const target = root.keepPage >= 0 ? root.keepPage : book.startPage
                const offset = root.keepPage >= 0 ? root.keepOffset : book.startOffset
                // Where it was left: once the pages before it have their real heights.
                if (target > 0 && book.loading) return
                restored = true
                root.keepPage = -1
                const it = pageItem(target)
                if (it && (target > 0 || offset > 0)) scrollTo(it.y + offset * it.height, false)
            }
            function step(direction) { scrollTo((scrollTarget > 0 && Math.abs(scrollTarget - contentY) > 2 ? scrollTarget : contentY) + direction * height * 0.85) }

            onContentYChanged: reportTimer.restart()
            Timer { id: reportTimer; interval: 250; onTriggered: strip.report() }
            Connections {
                target: book
                function onChapterChanged() { strip.restored = false; strip.scrollTo(0, false) }
                function onProgressChanged() { strip.restore() }
            }
            Component.onCompleted: restore()

            Repeater {
                id: pages
                model: book
                delegate: Item {
                    id: pageBox
                    required property int index
                    required property string pageId
                    required property int pageWidth
                    required property int pageHeight
                    required property bool ready
                    readonly property int dw: pageWidth > 0 ? Math.min(pageWidth, strip.decodeWidth) : strip.decodeWidth
                    readonly property int decodedHeight: pageWidth > 0 ? Math.round(pageHeight * dw / pageWidth) : 0
                    readonly property int sliceCount: decodedHeight > 0 ? Math.ceil(decodedHeight / 4096) : 1
                    // Only pages near the screen hold their pictures.
                    readonly property bool near: y + height > strip.contentY - strip.height * 1.5 && y < strip.contentY + strip.height * 2.5
                    width: strip.width
                    height: decodedHeight > 0 ? decodedHeight * strip.colWidth / dw : strip.colWidth * 1.45

                    Rectangle {
                        x: (parent.width - strip.colWidth) / 2
                        width: strip.colWidth
                        height: parent.height
                        color: "#0B0C10"
                        visible: !pageBox.ready
                        Spinner { anchors.centerIn: parent; width: 36; height: 36; running: parent.visible }
                    }
                    Column {
                        x: (parent.width - strip.colWidth) / 2
                        width: strip.colWidth
                        Repeater {
                            model: pageBox.ready ? pageBox.sliceCount : 0
                            delegate: Image {
                                required property int index
                                readonly property int slicePixels: Math.min(4096, pageBox.decodedHeight - index * 4096)
                                width: strip.colWidth
                                height: slicePixels * strip.colWidth / pageBox.dw
                                source: pageBox.near ? "image://comicpage/" + pageBox.pageId + "/" + index + "/" + pageBox.dw : ""
                                asynchronous: true
                                cache: false
                                smooth: true
                                mipmap: strip.colWidth < pageBox.dw
                            }
                        }
                    }
                }
            }

            ChapterEnd { width: strip.width; height: Math.max(260, strip.height * 0.45) }
        }
    }

    // --- Pages, one or two at a time ------------------------------------------------------------
    Component {
        id: pagedView
        ListView {
            id: pager
            readonly property bool spreads: root.mode === "double"
            orientation: ListView.Horizontal
            layoutDirection: root.mode === "rtl" ? Qt.RightToLeft : Qt.LeftToRight
            snapMode: ListView.SnapOneItem
            highlightRangeMode: ListView.StrictlyEnforceRange
            highlightMoveDuration: 180
            boundsBehavior: Flickable.StopAtBounds
            interactive: false
            cacheBuffer: width * 2
            model: spreads ? book.spreads : book

            property bool restored: false
            function firstPageOf(i) { return spreads ? (book.spreads[i] ? book.spreads[i][0] : 0) : i }
            function indexOfPage(p) {
                if (!spreads) return p
                for (let i = 0; i < book.spreads.length; ++i) if (book.spreads[i].indexOf(p) >= 0) return i
                return 0
            }
            function step(direction) {
                const last = count - 1
                // Past the last page: the end of the chapter, then the next one.
                if (direction > 0 && currentIndex >= last) {
                    if (root.atChapterEnd) root.nextChapter()
                    else root.atChapterEnd = true
                    return
                }
                if (root.atChapterEnd) {
                    root.atChapterEnd = false
                    if (direction < 0) return
                }
                currentIndex = Math.max(0, Math.min(last, currentIndex + direction))
            }
            onCurrentIndexChanged: if (restored && root.keepPage < 0) book.setPosition(firstPageOf(currentIndex), 0, currentIndex === count - 1)
            function restore() {
                if (restored || count === 0) return
                restored = true
                const target = root.keepPage >= 0 ? root.keepPage : book.startPage
                currentIndex = indexOfPage(target)
                positionViewAtIndex(currentIndex, ListView.Beginning)
                root.keepPage = -1
            }
            onCountChanged: restore()
            Connections {
                target: book
                function onChapterChanged() { pager.restored = false; root.atChapterEnd = false }
                // One page or two: the same page, in the new layout.
                function onModeChanged() { if (root.keepPage >= 0) { pager.restored = false; restoreLater.restart() } }
            }
            // After the model has switched (one page or two); it goes away with this view.
            Timer { id: restoreLater; interval: 0; onTriggered: pager.restore() }
            Component.onCompleted: restore()

            delegate: Item {
                id: slot
                required property int index
                required property var modelData
                width: pager.width
                height: pager.height
                // The pages this item shows: one, or a spread of two.
                readonly property var pageIndexes: pager.spreads ? modelData : [index]
                readonly property bool near: Math.abs(index - pager.currentIndex) <= 2

                Row {
                    anchors.centerIn: parent
                    layoutDirection: pager.layoutDirection
                    Repeater {
                        model: slot.pageIndexes
                        delegate: PageImage {
                            required property int modelData
                            page: modelData
                            boxWidth: pager.width / slot.pageIndexes.length
                            boxHeight: pager.height
                            load: slot.near
                        }
                    }
                }
            }

            WheelHandler {
                target: null
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                property real acc: 0
                onWheel: e => {
                    acc += e.angleDelta.y
                    if (Math.abs(acc) >= 120) {
                        pager.step(acc < 0 ? 1 : -1)
                        acc = 0
                    }
                }
            }
            // Clicks: the side the page turns to; the middle shows the controls.
            TapHandler {
                onTapped: (point) => {
                    const x = point.position.x / pager.width
                    if (x > 0.33 && x < 0.67) { root.lastMove = root.controlsShown ? 0 : Date.now(); return }
                    const forward = (x >= 0.67) !== (root.mode === "rtl")
                    pager.step(forward ? 1 : -1)
                }
            }
        }
    }

    // One page fitted into a box, cut into slices if it's taller than a texture can be.
    component PageImage: Item {
        id: pageImage
        property int page
        property real boxWidth
        property real boxHeight
        property bool load: true
        readonly property var info: book.count > page ? pageInfo(page) : null
        readonly property real nativeW: info ? info.w : 0
        readonly property real nativeH: info ? info.h : 0
        readonly property real fit: nativeW > 0 ? Math.min(boxWidth / nativeW, boxHeight / nativeH) : 1
        readonly property int dw: nativeW > 0 ? Math.min(nativeW, Math.round(nativeW * fit * root.dpr)) : Math.round(boxWidth * root.dpr)
        readonly property int decodedHeight: nativeW > 0 ? Math.round(nativeH * dw / nativeW) : 0
        readonly property int sliceCount: decodedHeight > 0 ? Math.ceil(decodedHeight / 4096) : 1
        width: nativeW > 0 ? nativeW * fit : boxWidth
        height: nativeW > 0 ? nativeH * fit : boxHeight

        Spinner { anchors.centerIn: parent; width: 36; height: 36; running: !(pageImage.info && pageImage.info.ready) }
        Column {
            Repeater {
                model: pageImage.info && pageImage.info.ready ? pageImage.sliceCount : 0
                delegate: Image {
                    required property int index
                    readonly property int slicePixels: Math.min(4096, pageImage.decodedHeight - index * 4096)
                    width: pageImage.width
                    height: slicePixels * pageImage.width / pageImage.dw
                    source: pageImage.load ? "image://comicpage/" + pageImage.info.id + "/" + index + "/" + pageImage.dw : ""
                    asynchronous: true
                    cache: false
                    smooth: true
                    mipmap: pageImage.width < pageImage.dw
                }
            }
        }
    }

    // The data of page [i] of the model: {id, w, h, ready} (pageInfo changes with the model).
    function pageInfo(i) {
        book.readyCount
        const idx = book.index(i, 0)
        return {
            id: book.data(idx, 257),
            w: book.data(idx, 258),
            h: book.data(idx, 259),
            ready: book.data(idx, 260)
        }
    }

    // After the last page: the next chapter, or the end of the series.
    component ChapterEnd: Item {
        Column {
            anchors.centerIn: parent
            spacing: 14
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: S.t("reader_end", [book.chapter.title || ""])
                style: Theme.titleLarge
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: book.chapterIndex + 1 >= book.chapterCount
                text: S.t("reader_last_chapter")
                style: Theme.bodyMedium
                color: Theme.textDim
            }
            PillButton {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: book.chapterIndex + 1 < book.chapterCount
                primary: true
                icon: "skip-next"
                text: S.t("reader_next_chapter") + (nextTitle() ? " · " + nextTitle() : "")
                onClicked: root.nextChapter()
                function nextTitle() {
                    const c = root.request && root.request.chapters ? root.request.chapters[book.chapterIndex + 1] : null
                    return c ? c.title : ""
                }
            }
        }
    }

    // The end of a chapter read page by page.
    Rectangle {
        anchors.fill: parent
        color: "#D9000000"
        visible: root.paged && root.atChapterEnd
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.atChapterEnd = false }
        ChapterEnd { anchors.fill: parent }
    }

    // --- Loading and errors ---------------------------------------------------------------------
    Column {
        anchors.centerIn: parent
        spacing: 16
        visible: book.error === "" && (book.mode === "" || book.count === 0)
        Spinner { anchors.horizontalCenter: parent.horizontalCenter; running: parent.visible; width: 48; height: 48 }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: book.count > 0 || book.downloadFraction >= 0
            text: book.downloadFraction >= 0 ? S.t("reader_downloading", [Math.round(book.downloadFraction * 100)])
                                             : S.t("reader_preparing", [book.readyCount, book.count])
            style: Theme.bodyMedium
            color: Theme.textDim
        }
    }
    Column {
        anchors.centerIn: parent
        width: Math.min(460, parent.width - 64)
        spacing: 16
        visible: book.error !== ""
        Label { width: parent.width; text: S.t("reader_error"); style: Theme.titleLarge; horizontalAlignment: Text.AlignHCenter }
        Label {
            width: parent.width
            visible: text !== ""
            text: book.error === "missing" ? S.t("reader_error_missing")
                : book.error === "auth" ? S.t("reader_server_error_auth")
                : book.error === "format" ? S.t("reader_unsupported")
                : book.error === "gone" ? S.t("reader_unavailable") : ""
            style: Theme.bodyMedium
            color: Theme.textDim
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
        PillButton { anchors.horizontalCenter: parent.horizontalCenter; text: S.t("desktop_back"); onClicked: root.close() }
    }

    // --- Controls -------------------------------------------------------------------------------
    HoverHandler {
        id: mouse
        onPointChanged: root.poke()
        cursorShape: root.controlsShown ? Qt.ArrowCursor : Qt.BlankCursor
    }

    Rectangle {
        id: topBar
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 84
        opacity: root.controlsShown ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 220 } }
        gradient: Gradient {
            GradientStop { position: 0; color: "#E6000000" }
            GradientStop { position: 1; color: "#00000000" }
        }
        HoverHandler { onHoveredChanged: root.poke() }
        RoundIconButton { id: back; x: 20; y: 16; icon: "back"; onClicked: root.close() }
        Column {
            anchors { left: back.right; leftMargin: 14; right: modes.left; rightMargin: 16; top: parent.top; topMargin: 15 }
            Label { width: parent.width; text: book.series.title || ""; style: Theme.titleMedium; elide: Text.ElideRight }
            Label { width: parent.width; text: book.chapter.title || ""; style: Theme.bodySmall; color: Theme.textDim; elide: Text.ElideRight }
        }
        Row {
            id: modes
            anchors { right: full.left; rightMargin: 14; top: parent.top; topMargin: 20 }
            spacing: 6
            Repeater {
                model: [["vertical", "reader_mode_vertical"], ["ltr", "reader_mode_ltr"], ["rtl", "reader_mode_rtl"], ["double", "reader_mode_double"]]
                delegate: Chip {
                    required property var modelData
                    text: S.t(modelData[1])
                    active: root.mode === modelData[0]
                    onClicked: root.changeMode(modelData[0])
                }
            }
        }
        RoundIconButton {
            id: full
            anchors { right: parent.right; rightMargin: 20; top: parent.top; topMargin: 16 }
            icon: root.fullscreen ? "fullscreen-exit" : "fullscreen"
            onClicked: root.toggleFullscreen()
        }
    }

    Rectangle {
        id: bottomBar
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 76
        opacity: root.controlsShown && book.count > 0 ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 220 } }
        gradient: Gradient {
            GradientStop { position: 0; color: "#00000000" }
            GradientStop { position: 1; color: "#E6000000" }
        }
        HoverHandler { onHoveredChanged: root.poke() }
        // Chapters at the ends, pages next to the bar (the arrows point where the page goes).
        RoundIconButton {
            id: prevChapterButton
            anchors { left: parent.left; leftMargin: 20; bottom: parent.bottom; bottomMargin: 16 }
            size: 38
            icon: "skip-next"
            mirror: true
            opacity: book.chapterIndex > 0 ? 1 : 0.35
            tooltip: S.t("reader_prev_chapter")
            onClicked: root.prevChapter()
        }
        RoundIconButton {
            id: prev
            anchors { left: prevChapterButton.right; leftMargin: 8; verticalCenter: prevChapterButton.verticalCenter }
            size: 38
            icon: "chevron-left"
            onClicked: root.turn(-1)
        }
        Slider {
            id: slider
            anchors { left: prev.right; leftMargin: 18; right: pageLabel.left; rightMargin: 18; verticalCenter: prev.verticalCenter }
            value: book.count > 1 ? book.page / (book.count - 1) : 0
            fill: Theme.accent
            onMoved: v => root.goToPage(Math.round(v * (book.count - 1)))
        }
        Label {
            id: pageLabel
            anchors { right: next.left; rightMargin: 18; verticalCenter: prev.verticalCenter }
            text: S.t("reader_pages_short", [Math.min(book.page + 1, book.count), book.count])
            style: Theme.labelLarge
            color: Theme.textDim
        }
        RoundIconButton {
            id: next
            objectName: "readerNext"
            anchors { right: nextChapterButton.left; rightMargin: 8; verticalCenter: nextChapterButton.verticalCenter }
            size: 38
            icon: "chevron-right"
            onClicked: root.turn(1)
        }
        RoundIconButton {
            id: nextChapterButton
            anchors { right: parent.right; rightMargin: 20; bottom: parent.bottom; bottomMargin: 16 }
            size: 38
            icon: "skip-next"
            opacity: book.chapterIndex + 1 < book.chapterCount ? 1 : 0.35
            tooltip: S.t("reader_next_chapter")
            onClicked: root.nextChapter()
        }
    }

    /** The arrow pointing [side] (-1 left, 1 right): in manga, left is forward. */
    function turn(side) {
        const v = view.item
        if (!v) return
        v.step(root.mode === "rtl" ? -side : side)
    }

    function setModeForTour(m) { changeMode(m) }
    function pageForTour() { return book.page }
    function goToPage(p) {
        if (!view.item) return
        if (root.mode === "vertical") {
            const it = view.item.pageItem(p)
            if (it) view.item.scrollTo(it.y, false)
        } else {
            view.item.currentIndex = view.item.indexOfPage(p)
        }
    }

    Keys.onPressed: e => {
        poke()
        const v = view.item
        const rtl = root.mode === "rtl"
        switch (e.key) {
        case Qt.Key_Escape: root.close(); break
        case Qt.Key_F: root.toggleFullscreen(); break
        case Qt.Key_Space:
        case Qt.Key_PageDown: if (v) v.step(e.modifiers & Qt.ShiftModifier ? -1 : 1); break
        case Qt.Key_PageUp: if (v) v.step(-1); break
        case Qt.Key_Down: if (v) root.mode === "vertical" ? v.scrollTo(v.contentY + 120) : v.step(1); break
        case Qt.Key_Up: if (v) root.mode === "vertical" ? v.scrollTo(v.contentY - 120) : v.step(-1); break
        case Qt.Key_Right: if (v) root.mode === "vertical" ? v.step(1) : v.step(rtl ? -1 : 1); break
        case Qt.Key_Left: if (v) root.mode === "vertical" ? v.step(-1) : v.step(rtl ? 1 : -1); break
        case Qt.Key_Home: goToPage(0); break
        case Qt.Key_End: goToPage(book.count - 1); break
        case Qt.Key_N: nextChapter(); break
        case Qt.Key_P: prevChapter(); break
        default: return
        }
        e.accepted = true
    }
}
