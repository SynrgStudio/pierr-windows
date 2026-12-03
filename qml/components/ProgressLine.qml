import QtQuick
import Pierr

// A thin progress bar along the bottom of a thumbnail.
Rectangle {
    property real fraction: 0
    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
    height: 3
    color: "#40FFFFFF"
    Rectangle {
        width: parent.width * Math.max(0, Math.min(1, parent.fraction))
        height: parent.height
        color: Theme.accent
    }
}
