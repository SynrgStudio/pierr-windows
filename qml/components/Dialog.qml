import QtQuick
import Pierr

// A modal question over the window: a title, a text, and two buttons.
Item {
    id: dialog
    property string title
    property string body
    property string confirmText
    property string cancelText: S.t("common_cancel")
    property bool shown: false
    property bool confirmEnabled: true
    /** Fields of a form, between the text and the buttons. */
    default property alias fields: extra.data
    signal confirmed()

    anchors.fill: parent
    visible: opacity > 0
    opacity: shown ? 1 : 0
    z: 100
    Behavior on opacity { NumberAnimation { duration: 150 } }

    Rectangle {
        anchors.fill: parent
        color: "#99000000"
        TapHandler { onTapped: dialog.shown = false }
    }
    Rectangle {
        anchors.centerIn: parent
        width: Math.min(460, parent.width - 64)
        height: content.implicitHeight + 48
        radius: 20
        color: Theme.surface
        border.color: Theme.outline
        // Takes the click, so what is behind doesn't get it too.
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds }
        Column {
            id: content
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 24 }
            spacing: 10
            Label { width: parent.width; text: dialog.title; style: Theme.headlineSmall; wrapMode: Text.WordWrap }
            Label {
                width: parent.width
                visible: dialog.body !== ""
                text: dialog.body
                style: Theme.bodyMedium
                color: Theme.textDim
                wrapMode: Text.WordWrap
            }
            Column {
                id: extra
                width: parent.width
                spacing: 10
                topPadding: children.length > 0 ? 6 : 0
            }
            Item { width: 1; height: 8 }
            Row {
                anchors.right: parent.right
                spacing: 8
                PillButton { text: dialog.cancelText; onClicked: dialog.shown = false }
                PillButton {
                    text: dialog.confirmText
                    primary: true
                    enabled: dialog.confirmEnabled
                    onClicked: {
                        dialog.shown = false
                        dialog.confirmed()
                    }
                }
            }
        }
    }
    Shortcut { enabled: dialog.shown; sequence: "Esc"; onActivated: dialog.shown = false }
}
