import QtQuick
import Pierr

// A thin horizontal slider (0–1): click or drag.
Item {
    id: slider
    property real value: 0
    property color fill: "white"
    signal moved(real value)

    implicitWidth: 120
    implicitHeight: 24

    function valueAt(x) { return Math.max(0, Math.min(1, x / width)) }

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: 4
        radius: 2
        color: "#40FFFFFF"
        Rectangle { width: parent.width * slider.value; height: parent.height; radius: 2; color: slider.fill }
    }
    Rectangle {
        width: 14; height: 14; radius: 7
        color: slider.fill
        anchors.verticalCenter: parent.verticalCenter
        x: slider.value * (slider.width) - width / 2
    }
    MouseArea {
        anchors.fill: parent
        preventStealing: true
        onPressed: e => slider.moved(slider.valueAt(e.x))
        onPositionChanged: e => { if (pressed) slider.moved(slider.valueAt(e.x)) }
    }
}
