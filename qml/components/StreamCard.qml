import QtQuick
import Pierr

// One source: its quality, name, tags, size, seeds and where it comes from; a download button.
Rectangle {
    id: card
    property var option
    // The trackers' count right now ({seeders, leechers}), or null when none answered.
    property var live: null
    property bool torrentsReady: false
    // Other devices of the account can take it ("Download on…"): the button shows even when this
    // computer can't download it itself.
    property bool canSend: false
    signal clicked()
    // [button] is where a menu opens from.
    signal downloadClicked(var button)
    signal rested()

    readonly property bool usable: option.kind === "Direct" || (option.kind === "Torrent" && torrentsReady)
    readonly property bool downloadable: usable || (canSend && option.kind !== "External")
    height: content.implicitHeight + 24
    radius: 14
    color: hover.hovered && usable ? Theme.surfaceHighest : Theme.surfaceHigh

    Row {
        id: content
        x: 12
        y: 12
        width: parent.width - 24
        spacing: 12
        // Unusable, or a torrent nobody is seeding right now: still there (and clickable), but dimmed.
        opacity: !card.usable ? 0.45 : card.live && card.live.seeders === 0 ? 0.55 : 1

        Rectangle {
            width: 58
            height: 32
            radius: 8
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: card.option.quality === "4K" ? "#F59E0B" : card.option.quality === "1080p" ? Theme.accentDeep : card.option.quality === "720p" ? "#475569" : "#2A2F38" }
                GradientStop { position: 1; color: card.option.quality === "4K" ? "#FDE68A" : card.option.quality === "1080p" ? Theme.accent : card.option.quality === "720p" ? "#64748B" : "#2A2F38" }
            }
            Label {
                anchors.centerIn: parent
                text: card.option.quality || "?"
                style: Theme.labelLarge
                color: card.option.quality === "4K" ? "#231400" : card.option.quality === "1080p" ? Theme.accentInk : card.option.quality === "720p" ? "white" : Theme.textDim
            }
        }
        Column {
            width: parent.width - 58 - 12 - (card.downloadable ? 52 : 0)
            spacing: 6
            Label { width: parent.width; text: card.option.title; style: Theme.bodyMedium; wrapMode: Text.WrapAnywhere; maximumLineCount: 2 }
            Flow {
                width: parent.width
                spacing: 5
                visible: card.option.cached || card.option.tags.length > 0
                Badge { visible: card.option.cached; text: S.t("streams_cached"); color: "#334ADE80"; textColor: Theme.good }
                Repeater {
                    model: card.option.tags
                    delegate: Badge {
                        required property string modelData
                        text: modelData
                        color: modelData === "CAM" ? "#33FB923C" : (modelData === "DV" || modelData === "HDR") ? "#33FACC15" : "#1FFFFFFF"
                        textColor: modelData === "CAM" ? Theme.warn : (modelData === "DV" || modelData === "HDR") ? Theme.gold : Theme.textDim
                    }
                }
            }
            Row {
                width: parent.width
                spacing: 5
                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    size: 13
                    color: Theme.textFaint
                    name: card.option.kind === "Torrent" ? "magnet" : card.option.kind === "External" ? "link" : card.option.cached ? "bolt" : "cloud"
                }
                Label {
                    width: parent.width - 18
                    style: Theme.bodySmall
                    color: Theme.textDim
                    text: {
                        const o = card.option
                        const parts = []
                        if (o.sizeLabel) parts.push(o.sizeLabel)
                        const live = card.live
                        // What the addon saw when it indexed the torrent, then what the trackers say now.
                        if (live && o.seeders >= 0) parts.push(S.p("streams_seeds_live", live.seeders, [o.seeders, live.seeders]))
                        else if (live) parts.push(S.p("streams_seeds", live.seeders, [live.seeders]))
                        else if (o.seeders >= 0) parts.push(S.p("streams_seeds", o.seeders, [o.seeders]))
                        if (o.source) parts.push(o.source)
                        if (o.languages.length) parts.push(o.languages.join(" "))
                        if (o.kind === "Torrent" && !card.torrentsReady) parts.push(S.t("streams_torrent_no_engine"))
                        return parts.join("  ·  ")
                    }
                }
            }
        }
        Rectangle {
            id: downloadButton
            // For --tour, only when it shows (a click on a hidden one lands on the card and plays it).
            objectName: card.downloadable ? "streamDownload" : ""
            visible: card.downloadable
            width: 40
            height: 40
            radius: 20
            color: downloadHover.hovered ? "#29FFFFFF" : "transparent"
            Icon { anchors.centerIn: parent; name: "download"; size: 22; color: Theme.textDim }
            HoverHandler { id: downloadHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: card.downloadClicked(downloadButton) }
        }
    }
    HoverHandler { id: hover; cursorShape: card.usable ? Qt.PointingHandCursor : Qt.ArrowCursor }
    TapHandler { enabled: card.usable; onTapped: card.clicked() }
    // Resting on a source (not just passing over it on the way down the list) starts it.
    Timer { interval: 250; running: hover.hovered; onTriggered: card.rested() }
}
