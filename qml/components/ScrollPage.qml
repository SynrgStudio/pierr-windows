import QtQuick
import Pierr

// A vertically scrolling page with smooth wheel steps (each notch eases toward a target;
// touchpads scroll by their pixels) and a thin scroll bar. Content goes in `content`.
Flickable {
    id: page
    default property alias content: column.data
    property alias column: column
    property real bottomPadding: 40
    /** Ctrl + wheel sends zoom(notches) instead of scrolling (the reader's column width). */
    property bool wheelZoom: false
    signal zoom(real notches)

    contentWidth: width
    contentHeight: column.height + bottomPadding
    clip: true
    interactive: false
    boundsBehavior: Flickable.StopAtBounds

    Column {
        id: column
        width: page.width
    }

    property real scrollTarget: 0
    NumberAnimation { id: anim; target: page; property: "contentY"; duration: 260; easing.type: Easing.OutCubic }
    function maxY() { return Math.max(0, contentHeight - height) }
    function scrollTo(y, animated) {
        scrollTarget = Math.max(0, Math.min(y, maxY()))
        anim.stop()
        if (animated === false) {
            contentY = scrollTarget
            return
        }
        anim.to = scrollTarget
        anim.start()
    }
    WheelHandler {
        target: null
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: e => {
            if (page.wheelZoom && (e.modifiers & Qt.ControlModifier)) {
                page.zoom(e.angleDelta.y / 120)
            } else if (e.pixelDelta.y !== 0) {
                anim.stop()
                page.contentY = Math.max(0, Math.min(page.contentY - e.pixelDelta.y, page.maxY()))
                page.scrollTarget = page.contentY
            } else if (e.angleDelta.y !== 0) {
                page.scrollTo((anim.running ? page.scrollTarget : page.contentY) - e.angleDelta.y * 1.4)
            }
        }
    }

    ScrollBar {
        flickable: page
    }
}
