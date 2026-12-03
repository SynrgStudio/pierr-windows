import QtQuick
import Pierr

// A round icon button on a translucent disc.
Rectangle {
    id: button
    property string icon
    property int size: 42
    property color tint: "white"
    property string tooltip
    signal clicked()

    width: size
    height: size
    radius: size / 2
    color: hover.hovered ? "#4DFFFFFF" : "#29FFFFFF"
    scale: tap.pressed ? 0.92 : 1
    Behavior on color { ColorAnimation { duration: 120 } }
    Behavior on scale { NumberAnimation { duration: 90 } }

    property bool mirror: false

    Icon {
        anchors.centerIn: parent
        mirror: button.mirror
        name: button.icon
        color: button.tint
        size: Math.round(button.size * 0.48)
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: button.clicked() }
}
