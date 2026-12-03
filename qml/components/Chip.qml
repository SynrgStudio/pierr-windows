import QtQuick
import Pierr

// A pill that is either chosen or not (season tabs, quality filters).
Rectangle {
    id: chip
    property alias text: label.text
    property bool active: false
    signal clicked()

    implicitWidth: label.implicitWidth + 32
    implicitHeight: 36
    radius: height / 2
    color: active ? Theme.accent : (hover.hovered ? Theme.surfaceHighest : Theme.surfaceHigh)
    Behavior on color { ColorAnimation { duration: 120 } }
    Label {
        id: label
        anchors.centerIn: parent
        style: Theme.labelLarge
        color: chip.active ? Theme.accentInk : Theme.text
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: chip.clicked() }
}
