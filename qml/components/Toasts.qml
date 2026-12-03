import QtQuick
import Pierr

// Short notes at the bottom of the window ("Downloading…"), like Android's toasts.
Item {
    id: toasts
    anchors.fill: parent
    property string message: ""

    function show(text) {
        message = text
        hideTimer.restart()
    }

    Timer { id: hideTimer; interval: 3500; onTriggered: toasts.message = "" }

    Rectangle {
        id: bubble
        anchors.horizontalCenter: parent.horizontalCenter
        y: toasts.message !== "" ? parent.height - height - 28 : parent.height
        opacity: toasts.message !== "" ? 1 : 0
        Behavior on y { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: 220 } }
        width: Math.min(560, text.implicitWidth + 36)
        height: text.implicitHeight + 24
        radius: 14
        color: Theme.surfaceHighest
        Label {
            id: text
            anchors.centerIn: parent
            width: Math.min(524, implicitWidth)
            text: toasts.message
            style: Theme.bodyMedium
            wrapMode: Text.WordWrap
        }
    }
}
