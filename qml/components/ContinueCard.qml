import QtQuick
import QtQuick.Effects
import QtQuick.Window
import Pierr

// A Continue watching card: the episode's still (or the backdrop), progress, and what is left.
Item {
    id: card
    property var entry
    property int cardWidth: 300
    signal clicked()
    signal removed()

    width: cardWidth
    height: thumb.height + 52

    Item {
        id: thumb
        width: card.cardWidth
        height: Math.round(card.cardWidth * 9 / 16)

        Rectangle { anchors.fill: parent; radius: 12; color: Theme.surfaceHigh }
        Image {
            id: image
            anchors.fill: parent
            source: card.entry.still ? Theme.img(card.entry.still, "w300") : Theme.img(card.entry.backdrop, "w780")
            sourceSize: Qt.size(card.cardWidth * Screen.devicePixelRatio, thumb.height * Screen.devicePixelRatio)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            visible: false
        }
        MultiEffect {
            anchors.fill: parent
            source: image
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
            visible: image.status === Image.Ready
        }
        Item {
            id: mask
            anchors.fill: parent
            layer.enabled: true
            visible: false
            Rectangle { anchors.fill: parent; radius: 12 }
        }
        Item {
            anchors.fill: parent
            clip: true
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 3
                color: "#40FFFFFF"
                Rectangle {
                    width: parent.width * card.entry.fraction
                    height: parent.height
                    color: Theme.accent
                }
            }
        }
        Rectangle {
            anchors.centerIn: parent
            width: 46; height: 46; radius: 23
            color: Theme.accent
            visible: hover.hovered
            Icon { anchors.centerIn: parent; name: "play"; color: Theme.accentInk }
        }
        Rectangle {
            anchors.fill: parent
            radius: 12
            color: "transparent"
            border.width: hover.hovered ? 2 : 0
            border.color: Theme.accent
        }
        // Takes it off Continue watching.
        Rectangle {
            id: remove
            objectName: "continueRemove"
            anchors { top: parent.top; right: parent.right; margins: 8 }
            width: 30; height: 30; radius: 15
            color: removeHover.hovered ? "#F0202630" : "#B0101318"
            border.color: removeHover.hovered ? Theme.outline : "transparent"
            opacity: hover.hovered ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 140 } }
            Icon { anchors.centerIn: parent; name: "close"; size: 18 }
            HoverHandler { id: removeHover; cursorShape: Qt.PointingHandCursor }
            // Takes the click for itself, so the card doesn't open too.
            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: card.removed() }
        }
    }
    Column {
        anchors { top: thumb.bottom; topMargin: 8; left: parent.left; right: parent.right }
        spacing: 2
        Label { width: parent.width; text: card.entry.title; style: Theme.titleSmall }
        Label {
            width: parent.width
            style: Theme.bodySmall
            color: Theme.textDim
            text: {
                const e = card.entry
                const left = e.remainingMin > 0 ? S.t("home_minutes_left", [e.remainingMin]) : S.t("home_almost_done")
                const code = e.season !== undefined && e.season !== null && e.episode !== undefined && e.episode !== null
                        ? S.t("common_episode_code", [e.season, e.episode]) + "  ·  " : ""
                return code + left
            }
        }
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: card.clicked() }
}
