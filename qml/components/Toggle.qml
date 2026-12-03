import QtQuick
import Pierr

// A setting with a switch: a title, a hint below, the switch on the right. The whole row toggles.
Item {
    id: row
    property string title
    property string hint
    property bool checked: false
    signal toggled(bool on)

    implicitHeight: Math.max(texts.implicitHeight, 28) + 12
    width: parent ? parent.width : 300

    Column {
        id: texts
        anchors { left: parent.left; right: knob.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
        spacing: 2
        Label { width: parent.width; text: row.title; style: Theme.bodyLarge; wrapMode: Text.WordWrap }
        Label { width: parent.width; visible: row.hint !== ""; text: row.hint; style: Theme.bodySmall; color: Theme.textDim; wrapMode: Text.WordWrap }
    }
    Rectangle {
        id: knob
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: 46
        height: 26
        radius: 13
        color: row.checked ? Theme.accent : Theme.surfaceHighest
        border.color: row.checked ? Theme.accent : Theme.outlineStrong
        Behavior on color { ColorAnimation { duration: 140 } }
        Rectangle {
            width: 20; height: 20; radius: 10
            anchors.verticalCenter: parent.verticalCenter
            x: row.checked ? parent.width - width - 3 : 3
            color: row.checked ? Theme.accentInk : Theme.textDim
            Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: row.toggled(!row.checked) }
}
