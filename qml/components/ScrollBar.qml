import QtQuick
import Pierr

// A thin scroll bar for a Flickable: shows while scrolling or under the mouse, and can be dragged.
Item {
    id: bar
    property Flickable flickable
    readonly property real ratio: flickable && flickable.contentHeight > 0 ? flickable.height / flickable.contentHeight : 1
    parent: flickable
    anchors { right: parent ? parent.right : undefined; top: parent ? parent.top : undefined; bottom: parent ? parent.bottom : undefined }
    width: 12
    z: 10
    visible: ratio < 1

    property bool active: hover.hovered || drag.active || (flickable && flickable.moving) || recent.running
    Timer { id: recent; interval: 900 }
    Connections {
        target: bar.flickable
        function onContentYChanged() { recent.restart() }
    }

    Rectangle {
        id: thumb
        x: bar.width - width - 3
        width: hover.hovered || drag.active ? 7 : 4
        radius: width / 2
        color: hover.hovered || drag.active ? Theme.textDim : Theme.textFaint
        opacity: bar.active ? 0.9 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        Behavior on width { NumberAnimation { duration: 120 } }
        height: Math.max(36, bar.height * bar.ratio)
        y: bar.flickable ? (bar.flickable.contentY / Math.max(1, bar.flickable.contentHeight - bar.flickable.height)) * (bar.height - height) : 0
    }
    HoverHandler { id: hover }
    DragHandler {
        id: drag
        target: null
        xAxis.enabled: false
        property real startY: 0
        onActiveChanged: if (active) startY = bar.flickable.contentY
        onTranslationChanged: {
            const range = bar.height - thumb.height
            if (range <= 0) return
            const max = bar.flickable.contentHeight - bar.flickable.height
            bar.flickable.contentY = Math.max(0, Math.min(max, startY + translation.y / range * max))
        }
    }
}
