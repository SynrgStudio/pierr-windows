import QtQuick
import Pierr

// A round player button: translucent, accent when its panel is open.
Rectangle {
    id: button
    property string icon
    property int size: 42
    property bool active: false
    signal clicked()

    width: size
    height: size
    radius: size / 2
    color: active ? Theme.accent : (hover.hovered ? "#55FFFFFF" : "#33FFFFFF")
    scale: tap.pressed ? 0.92 : 1
    Behavior on color { ColorAnimation { duration: 120 } }
    Behavior on scale { NumberAnimation { duration: 90 } }
    Icon {
        anchors.centerIn: parent
        name: button.icon
        size: Math.round(button.size * 0.5)
        color: button.active ? Theme.accentInk : "white"
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: button.clicked() }
}
