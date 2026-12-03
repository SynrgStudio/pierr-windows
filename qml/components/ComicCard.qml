import QtQuick
import Pierr

// A comic or webtoon cover with its title under it: a series in the library, or a chapter to carry
// on with (then with how far it got, and an X to take it off "Continue reading").
Item {
    id: card
    property string cover
    property string title
    property string subtitle
    property real fraction: -1
    property string badge: ""
    property bool removable: false
    property int cardWidth: 168
    signal clicked()
    signal removed()

    width: cardWidth
    height: coverBox.height + 50

    Item {
        id: coverBox
        width: card.cardWidth
        height: Math.round(card.cardWidth * 1.5)
        scale: hover.hovered ? 1.04 : 1
        Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        z: 1

        Label {
            anchors.centerIn: parent
            width: parent.width - 24
            text: card.title
            style: Theme.titleSmall
            color: Theme.textDim
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            maximumLineCount: 4
            z: -1
        }
        RoundImage {
            anchors.fill: parent
            source: card.cover
            placeholder: "transparent"
        }
        Rectangle {
            anchors.fill: parent
            radius: 12
            color: Theme.surfaceHigh
            z: -2
        }
        Item {
            anchors.fill: parent
            clip: true
            visible: card.fraction >= 0
            ProgressLine { fraction: card.fraction }
        }
        Rectangle {
            anchors.fill: parent
            radius: 12
            color: "transparent"
            border.width: hover.hovered ? 2 : 1
            border.color: hover.hovered ? Theme.accent : Theme.outline
        }
        Rectangle {
            visible: card.badge !== ""
            anchors { top: parent.top; left: parent.left; margins: 8 }
            width: badgeText.implicitWidth + 14
            height: 22
            radius: 6
            color: "#CC07080B"
            Label { id: badgeText; anchors.centerIn: parent; text: card.badge; style: Theme.labelSmall; color: Theme.text }
        }
        Rectangle {
            visible: card.removable
            anchors { top: parent.top; right: parent.right; margins: 8 }
            width: 30; height: 30; radius: 15
            color: removeHover.hovered ? "#F0202630" : "#B0101318"
            border.color: removeHover.hovered ? Theme.outline : "transparent"
            opacity: hover.hovered ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 140 } }
            Icon { anchors.centerIn: parent; name: "close"; size: 18 }
            HoverHandler { id: removeHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; enabled: parent.opacity > 0; onTapped: card.removed() }
        }
    }
    Column {
        anchors { top: coverBox.bottom; topMargin: 8; left: parent.left; right: parent.right }
        spacing: 2
        Label { width: parent.width; text: card.title; style: Theme.titleSmall; color: hover.hovered ? Theme.text : Theme.textDim; elide: Text.ElideRight }
        Label { width: parent.width; visible: card.subtitle !== ""; text: card.subtitle; style: Theme.bodySmall; color: Theme.textFaint; elide: Text.ElideRight }
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: card.clicked() }
}
