import QtQuick
import Pierr

// A rounded button with an optional icon: primary (accent) or glass (translucent).
Rectangle {
    id: button
    property string text
    property string icon
    property bool primary: false
    property bool enabled: true
    property color tint: primary ? Theme.accentInk : Theme.text
    signal clicked()

    implicitWidth: row.implicitWidth + 44
    implicitHeight: 46
    radius: height / 2
    color: primary ? (hover.hovered && enabled ? Theme.accentHover : Theme.accent)
                   : (hover.hovered && enabled ? Theme.glassHover : Theme.glass)
    opacity: enabled ? 1 : 0.5
    scale: tap.pressed ? 0.97 : 1
    Behavior on color { ColorAnimation { duration: 120 } }
    Behavior on scale { NumberAnimation { duration: 90 } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 8
        Icon {
            visible: button.icon !== ""
            name: button.icon
            color: button.tint
            size: 20
            anchors.verticalCenter: parent.verticalCenter
        }
        Label {
            text: button.text
            style: Theme.labelLarge
            color: button.tint
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    HoverHandler { id: hover; cursorShape: button.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor }
    TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; enabled: button.enabled; onTapped: button.clicked() }
}
