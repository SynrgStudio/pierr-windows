import QtQuick
import Pierr

// A title, a line of text and an optional action, centered in the screen (empty lists, errors).
Column {
    id: message
    property string title
    property string body
    property string actionText
    signal action()

    anchors.centerIn: parent
    width: Math.min(460, parent ? parent.width - 64 : 460)
    spacing: 8

    Label {
        width: parent.width
        text: message.title
        style: Theme.titleLarge
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
    }
    Label {
        width: parent.width
        visible: message.body !== ""
        text: message.body
        style: Theme.bodyMedium
        color: Theme.textDim
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    Item { width: 1; height: 10; visible: message.actionText !== "" }
    PillButton {
        visible: message.actionText !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        text: message.actionText
        primary: true
        onClicked: message.action()
    }
}
