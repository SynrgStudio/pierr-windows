import QtQuick
import Pierr

// A horizontal row of cards (any delegate). The wheel scrolls the page, not the row: the row
// moves with the arrows that show on hover, or a touchpad's sideways swipe.
Item {
    id: row
    property alias model: list.model
    property alias delegate: list.delegate
    property alias spacing: list.spacing
    property alias list: list
    property int gutter: Theme.gutter
    /** The delegates' height (posters: 168 × 1.5 + caption). */
    property int rowHeight: 284
    /** Where the arrows sit, from the top. */
    property int arrowCenter: 126

    width: parent ? parent.width : 0
    height: rowHeight

    ListView {
        id: list
        anchors.fill: parent
        orientation: ListView.Horizontal
        interactive: false
        leftMargin: row.gutter
        rightMargin: row.gutter
        spacing: 16
        cacheBuffer: 600
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true

        NumberAnimation on contentX { id: slide; running: false; duration: 420; easing.type: Easing.OutCubic }
        function page(direction) {
            const min = -leftMargin
            const max = Math.max(min, contentWidth - width + rightMargin)
            slide.stop()
            slide.to = Math.max(min, Math.min(contentX + direction * (width - 240), max))
            slide.start()
        }
    }

    HoverHandler { id: rowHover }
    WheelHandler {
        target: null
        acceptedDevices: PointerDevice.TouchPad
        orientation: Qt.Horizontal
        onWheel: e => {
            const min = -list.leftMargin
            const max = Math.max(min, list.contentWidth - list.width + list.rightMargin)
            list.contentX = Math.max(min, Math.min(list.contentX - e.pixelDelta.x, max))
        }
    }

    Repeater {
        model: [-1, 1]
        delegate: Rectangle {
            required property int modelData
            readonly property bool canMove: modelData < 0 ? list.contentX > -list.leftMargin + 1
                                                          : list.contentX < list.contentWidth - list.width + list.rightMargin - 1
            objectName: modelData < 0 ? "rowArrowLeft" : "rowArrowRight"
            y: row.arrowCenter - height / 2
            x: modelData < 0 ? 8 : row.width - width - 8
            z: 2
            width: 44; height: 44; radius: 22
            color: arrowHover.hovered ? Theme.surfaceHighest : Theme.surfaceHigh
            border.color: Theme.outline
            opacity: rowHover.hovered && canMove ? 0.96 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 140 } }
            Icon { anchors.centerIn: parent; name: parent.modelData < 0 ? "chevron-left" : "chevron-right" }
            HoverHandler { id: arrowHover; cursorShape: Qt.PointingHandCursor }
            // Takes the click for itself, so the card under the arrow doesn't open too.
            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: list.page(parent.modelData) }
        }
    }
}
