import QtQuick
import QtQuick.Effects
import QtQuick.Window
import Pierr

// A poster that grows a little and gets an outline under the mouse. hovered(item) fires once the
// mouse rests on it (to fetch the title's page ahead).
Item {
    id: card
    property var item
    property int cardWidth: 168
    property string caption: item ? item.title : ""
    property color captionColor: hover.hovered ? Theme.text : Theme.textDim
    property bool highlighted: false
    property string badge: ""
    signal clicked()
    signal rested()
    signal loaded()

    width: cardWidth
    height: posterBox.height + (caption !== "" ? 28 : 0)

    readonly property string posterUrl: item && item.posterPath ? Theme.img(item.posterPath, "w342") : ""

    Item {
        id: posterBox
        width: card.cardWidth
        height: Math.round(card.cardWidth * 1.5)
        scale: hover.hovered ? 1.04 : 1
        Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        z: 1

        Rectangle {
            anchors.fill: parent
            radius: 12
            color: Theme.surfaceHigh
        }
        Label {
            anchors.centerIn: parent
            width: parent.width - 24
            visible: image.status !== Image.Ready
            text: card.item ? card.item.title : ""
            style: Theme.titleSmall
            color: Theme.textDim
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            maximumLineCount: 4
        }
        Image {
            id: image
            anchors.fill: parent
            source: card.posterUrl
            // Decoded at the size it is shown (on this screen's pixel density).
            sourceSize: Qt.size(card.cardWidth * Screen.devicePixelRatio, Math.round(card.cardWidth * 1.5) * Screen.devicePixelRatio)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            smooth: true
            mipmap: true
            visible: false
            onStatusChanged: if (status === Image.Ready) card.loaded()
        }
        MultiEffect {
            anchors.fill: parent
            source: image
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
            opacity: image.status === Image.Ready ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 200 } }
        }
        Item {
            id: mask
            anchors.fill: parent
            layer.enabled: true
            layer.smooth: true
            visible: false
            Rectangle { anchors.fill: parent; radius: 12 }
        }
        Rectangle {
            anchors.fill: parent
            radius: 12
            color: "transparent"
            border.width: hover.hovered || card.highlighted ? 2 : 1
            border.color: hover.hovered || card.highlighted ? Theme.accent : Theme.outline
        }
        Rectangle {
            visible: card.badge !== ""
            anchors { top: parent.top; left: parent.left; margins: 8 }
            width: badgeText.implicitWidth + 14
            height: 22
            radius: 6
            color: "#CC07080B"
            Label {
                id: badgeText
                anchors.centerIn: parent
                text: card.badge
                style: Theme.labelSmall
                color: Theme.text
            }
        }
    }
    Label {
        visible: card.caption !== ""
        anchors { top: posterBox.bottom; topMargin: 8; left: parent.left; right: parent.right }
        text: card.caption
        style: Theme.bodySmall
        color: card.captionColor
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: card.clicked() }
    Timer {
        interval: 140
        running: hover.hovered
        onTriggered: card.rested()
    }
}
