import QtQuick
import Pierr

// A one-line text field in a rounded box, with a placeholder and an optional leading icon.
Rectangle {
    id: box
    property alias text: input.text
    property alias input: input
    property string placeholder
    property string icon
    property bool password: false
    signal accepted()

    implicitHeight: 52
    radius: 16
    color: Theme.surfaceHigh
    border.width: input.activeFocus ? 1 : 0
    border.color: Theme.outlineStrong

    Row {
        anchors { fill: parent; leftMargin: 18; rightMargin: 18 }
        spacing: 12
        Icon {
            visible: box.icon !== ""
            name: box.icon
            color: Theme.textDim
            size: 22
            anchors.verticalCenter: parent.verticalCenter
        }
        Item {
            width: parent.width - (box.icon !== "" ? 34 : 0)
            height: parent.height
            Label {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width
                visible: input.text === "" && !input.preeditText
                text: box.placeholder
                style: Theme.bodyLarge
                color: Theme.textFaint
            }
            TextInput {
                id: input
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width
                color: Theme.text
                font.pixelSize: Theme.bodyLarge.size
                selectionColor: Theme.accentContainer
                selectedTextColor: Theme.text
                selectByMouse: true
                clip: true
                echoMode: box.password ? TextInput.Password : TextInput.Normal
                onAccepted: box.accepted()
                cursorDelegate: Rectangle {
                    width: 2
                    color: Theme.accent
                    visible: input.activeFocus && input.cursorVisible
                }
            }
        }
    }
    TapHandler { onTapped: input.forceActiveFocus() }
    HoverHandler { cursorShape: Qt.IBeamCursor }
}
