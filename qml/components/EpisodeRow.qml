import QtQuick
import Pierr

// One episode: still with progress, number and name, length or air date, overview, and a
// "watched" check.
Rectangle {
    id: row
    property var episode
    property var progress
    property bool watched: false
    property string download: ""
    signal clicked()
    signal toggleWatched()

    readonly property bool released: episode.released
    height: content.implicitHeight + 24
    radius: 14
    color: hover.hovered && released ? Theme.surface : "transparent"

    Row {
        id: content
        x: 12
        y: 12
        width: parent.width - 24
        spacing: 18
        opacity: row.released ? 1 : 0.5

        Item {
            width: 220
            height: 124
            RoundImage {
                anchors.fill: parent
                radius: 10
                source: row.episode.stillPath ? Theme.img(row.episode.stillPath, "w300") : ""
            }
            Rectangle {
                anchors.centerIn: parent
                width: 38; height: 38; radius: 19
                color: hover.hovered ? Theme.accent : "#66000000"
                Icon { anchors.centerIn: parent; name: "play"; size: 20; color: hover.hovered ? Theme.accentInk : "white" }
            }
            Item {
                anchors.fill: parent
                visible: row.watched || (row.progress !== undefined && row.progress.fraction > 0.01)
                clip: true
                ProgressLine { fraction: row.watched ? 1 : (row.progress ? row.progress.fraction : 0) }
            }
        }
        Column {
            width: parent.width - 220 - 18 - (row.released ? 62 : 0)
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4
            Label {
                width: parent.width
                text: row.episode.number + ". " + row.episode.name
                style: Theme.titleMedium
                wrapMode: Text.WordWrap
                maximumLineCount: 2
            }
            Label {
                readonly property string meta: {
                    const parts = []
                    if (row.episode.runtime > 0) parts.push(S.t("detail_runtime_min", [row.episode.runtime]))
                    if (!row.released && row.episode.airDate) parts.push(S.t("detail_airs_on", [row.episode.airDate]))
                    if (row.watched) parts.push(S.t("watched_episode_done"))
                    if (row.download) parts.push(row.download)
                    return parts.join("  ·  ")
                }
                visible: meta !== ""
                width: parent.width
                text: meta
                style: Theme.bodySmall
                color: row.watched ? Theme.accent : Theme.textFaint
            }
            Label {
                visible: text !== ""
                width: parent.width
                text: row.episode.overview || ""
                style: Theme.bodyMedium
                color: Theme.textDim
                wrapMode: Text.WordWrap
                maximumLineCount: 2
            }
        }
        Item {
            visible: row.released
            width: 44
            height: 44
            anchors.verticalCenter: parent.verticalCenter
            Rectangle {
                anchors.centerIn: parent
                width: 28; height: 28; radius: 14
                color: row.watched ? Theme.accent : "transparent"
                border.width: 1.5
                border.color: row.watched ? Theme.accent : "#59FFFFFF"
                Icon { anchors.centerIn: parent; name: "check"; size: 17; color: row.watched ? Theme.accentInk : Theme.textFaint }
            }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            // Takes the click for itself, so the row behind doesn't open the episode too.
            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: row.toggleWatched() }
        }
    }
    HoverHandler { id: hover; cursorShape: row.released ? Qt.PointingHandCursor : Qt.ArrowCursor }
    TapHandler { enabled: row.released; onTapped: row.clicked() }
}
