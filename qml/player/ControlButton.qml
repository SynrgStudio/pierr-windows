import QtQuick
import Pierr

// A round player button: translucent, accent when its panel is open. [hint] shows under it on hover.
Rectangle {
    id: button
    property string icon
    property int size: 42
    property bool active: false
    property string hint: ""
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
    Rectangle {
        anchors { top: parent.bottom; topMargin: 8; horizontalCenter: parent.horizontalCenter }
        visible: button.hint !== "" && hover.hovered
        width: hintLabel.implicitWidth + 20
        height: hintLabel.implicitHeight + 10
        radius: height / 2
        color: "#E0000000"
        Label { id: hintLabel; anchors.centerIn: parent; text: button.hint; style: Theme.labelMedium; color: "white" }
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: button.clicked() }
}
