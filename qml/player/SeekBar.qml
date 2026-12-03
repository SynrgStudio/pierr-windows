import QtQuick
import Pierr

// The seek bar: thin, thicker under the mouse, with the time where the mouse is. A click jumps
// there; a drag previews and jumps on release. Times are in milliseconds.
Item {
    id: bar
    property real position: 0
    property real duration: 0
    /** What is loaded: [start, end] fractions of the video. */
    property var loaded: []
    signal seekTo(real ms)

    property real dragFraction: -1
    readonly property bool active: area.containsMouse || area.pressed
    readonly property real fraction: dragFraction >= 0 ? dragFraction : (duration > 0 ? Math.min(1, position / duration) : 0)

    height: 30

    function clock(ms) {
        const s = Math.max(0, Math.floor(ms / 1000))
        const h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60), sec = s % 60
        const two = n => (n < 10 ? "0" : "") + n
        return h > 0 ? h + ":" + two(m) + ":" + two(sec) : m + ":" + two(sec)
    }

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: bar.active ? 6 : 4
        radius: 3
        color: "#40FFFFFF"
        Behavior on height { NumberAnimation { duration: 120 } }
        Repeater {
            model: bar.loaded
            delegate: Rectangle {
                required property var modelData
                x: parent.width * modelData[0]
                width: Math.max(2, parent.width * (modelData[1] - modelData[0]))
                height: parent.height
                radius: 3
                color: "#66FFFFFF"
            }
        }
        Rectangle { width: parent.width * bar.fraction; height: parent.height; radius: 3; color: Theme.accent }
    }
    Rectangle {
        visible: bar.active
        width: 14; height: 14; radius: 7
        color: Theme.accent
        anchors.verticalCenter: parent.verticalCenter
        x: bar.fraction * bar.width - width / 2
    }
    Rectangle {
        readonly property real at: area.pressed ? bar.dragFraction * bar.width : area.mouseX
        visible: bar.active && bar.duration > 0
        x: Math.max(0, Math.min(bar.width - width, at - width / 2))
        y: -26
        width: time.implicitWidth + 12
        height: time.implicitHeight + 4
        radius: 6
        color: "#E0101318"
        Label {
            id: time
            anchors.centerIn: parent
            text: bar.clock(Math.max(0, Math.min(1, parent.at / bar.width)) * bar.duration)
            style: Theme.labelMedium
            color: "white"
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        cursorShape: Qt.PointingHandCursor
        onPressed: e => bar.dragFraction = Math.max(0, Math.min(1, e.x / bar.width))
        onPositionChanged: e => { if (pressed) bar.dragFraction = Math.max(0, Math.min(1, e.x / bar.width)) }
        onReleased: {
            if (bar.duration > 0) bar.seekTo(bar.dragFraction * bar.duration)
            bar.dragFraction = -1
        }
    }
}
