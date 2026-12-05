import QtQuick
import Pierr

// The sources of a movie or episode, by addon, in a panel on the right.
Item {
    id: panel
    property var ui: null
    property string title
    property var downloaded
    property bool torrentsReady: false
    // The account's other devices ([{id, name, computer}]): with any, the download button asks
    // where ("Download on…").
    property var devices: []
    // Signed in: the button always asks, so a download never starts here without asking; with no other
    // devices yet, the menu says how they show up.
    property bool askWhere: false
    signal warm(var saved)
    signal playDownloaded(var item)
    signal download(var saved)
    signal sendTo(var device, var saved)
    signal dismiss()
    signal cancelAuto()
    signal pick(var saved)

    property string filter: "all"
    readonly property bool open: ui !== null && ui !== undefined
    visible: open || slide.running || sheet.x < width
    z: 50

    function matches(option) {
        switch (filter) {
        case "4K": return option.quality === "4K"
        case "1080p": return option.quality === "1080p"
        case "720p": return option.quality === "720p"
        case "other": return option.quality === "SD" || option.quality === ""
        default: return true
        }
    }

    // "Same source as last time" is the likeliest pick: its torrent starts as the panel opens.
    onUiChanged: {
        // ui itself, not open: its binding may not have caught up yet when this runs.
        if (!ui) return
        const resume = ui.resume
        if (resume && resume.lastStream && !resume.lastStream.url && torrentsReady && warmed !== resume.lastStream.infoHash) {
            warmed = resume.lastStream.infoHash
            warm(resume.lastStream)
        }
    }
    onOpenChanged: if (!open) { warmed = ""; filter = "all"; sendMenu.close() }
    property string warmed: ""

    Rectangle {
        anchors.fill: parent
        color: "#99000000"
        opacity: panel.open ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 180 } }
        TapHandler { enabled: panel.open; onTapped: panel.dismiss() }
    }

    Rectangle {
        id: sheet
        width: Math.min(620, panel.width)
        height: panel.height
        x: panel.open ? panel.width - width : panel.width
        Behavior on x { NumberAnimation { id: slide; duration: 220; easing.type: Easing.OutCubic } }
        color: Theme.surface
        // Keeps clicks on the panel from reaching the backdrop, which closes it.
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds }

        Item {
            id: header
            anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 24; rightMargin: 24; topMargin: 24 }
            height: 52
            Column {
                anchors { left: parent.left; right: close.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                Label { width: parent.width; text: panel.title; style: Theme.headlineSmall }
                Label {
                    width: parent.width
                    style: Theme.bodyMedium
                    color: Theme.textDim
                    text: {
                        const t = panel.ui ? panel.ui.target : null
                        if (!t || t.season === undefined || t.season === null) return S.t("streams_pick")
                        return S.t("common_season_n", [t.season]) + " · " + S.t("common_episode_n", [t.episode]) + (t.episodeTitle ? " — " + t.episodeTitle : "")
                    }
                }
            }
            RoundIconButton { id: close; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "close"; onClicked: panel.dismiss() }
        }

        Row {
            id: filters
            anchors { left: parent.left; top: header.bottom; leftMargin: 24; topMargin: 16 }
            spacing: 8
            Repeater {
                model: [["all", S.t("streams_filter_all")], ["4K", "4K"], ["1080p", "1080p"], ["720p", "720p"], ["other", S.t("streams_filter_other")]]
                delegate: Chip {
                    required property var modelData
                    text: modelData[1]
                    active: panel.filter === modelData[0]
                    onClicked: panel.filter = modelData[0]
                }
            }
        }

        ScrollPage {
            id: list
            anchors { left: parent.left; right: parent.right; top: filters.bottom; bottom: parent.bottom; topMargin: 8 }
            bottomPadding: 28
            column.spacing: 8

            Item { width: 1; height: 1 }

            Highlight {
                visible: panel.filter === "all" && panel.downloaded !== undefined && panel.downloaded !== null && panel.downloaded.status === "Done"
                icon: "downloaded"
                title: S.t("streams_play_download")
                body: S.t("streams_download_offline")
                onClicked: panel.playDownloaded(panel.downloaded)
            }
            Highlight {
                readonly property var saved: panel.ui && panel.ui.resume && panel.ui.resume.lastStream && !(panel.ui.resume.lastStream.url || "").startsWith("file://") ? panel.ui.resume.lastStream : null
                visible: panel.filter === "all" && saved !== null
                icon: "play"
                title: S.t("streams_resume_same")
                usable: saved !== null && (!!saved.url || panel.torrentsReady)
                body: {
                    if (!saved) return ""
                    const min = Math.floor((panel.ui.resume.positionMs || 0) / 60000)
                    return [saved.label, saved.addonName, min > 0 ? S.t("streams_from_min", [min]) : ""].filter(s => s).join(" · ")
                }
                onClicked: panel.pick(saved)
            }
            Rectangle {
                visible: panel.ui !== null && panel.ui !== undefined && panel.ui.auto
                x: 20
                width: list.width - 40
                height: 52
                radius: 14
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "#0C3A52" }
                    GradientStop { position: 1; color: "#102536" }
                }
                border.color: "#597DD3FC"
                Row {
                    anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
                    spacing: 12
                    Spinner { width: 22; height: 22; running: true; anchors.verticalCenter: parent.verticalCenter }
                    Label {
                        // Resuming without a saved source: says where it picks up.
                        readonly property var resume: panel.ui ? panel.ui.resume : null
                        readonly property int fromMin: resume && !resume.lastStream ? Math.floor((resume.positionMs || 0) / 60000) : 0
                        text: fromMin > 0 ? S.t("streams_auto_resuming", [fromMin]) : S.t("streams_auto_choosing")
                        style: Theme.titleSmall
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
                Label {
                    anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    text: S.t("streams_auto_cancel")
                    style: Theme.labelLarge
                    color: Theme.accent
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: panel.cancelAuto() }
                }
            }
            Label {
                visible: panel.ui !== null && panel.ui !== undefined && !!panel.ui.error
                x: 28
                width: list.width - 56
                text: panel.ui ? panel.ui.error || "" : ""
                style: Theme.bodyMedium
                color: Theme.textDim
                wrapMode: Text.WordWrap
            }
            Repeater {
                model: panel.ui ? panel.ui.groups : []
                delegate: Column {
                    required property var modelData
                    readonly property var visibleStreams: modelData.streams.filter(o => panel.matches(o))
                    x: 20
                    width: list.width - 40
                    spacing: 8
                    Item {
                        width: parent.width
                        height: 34
                        Label { anchors { left: parent.left; leftMargin: 4; bottom: parent.bottom; bottomMargin: 4 } text: modelData.addon.name; style: Theme.labelLarge }
                        Spinner { visible: modelData.state === "loading"; running: visible; width: 16; height: 16; anchors { right: parent.right; bottom: parent.bottom; bottomMargin: 6 } }
                        Label {
                            visible: modelData.state !== "loading"
                            anchors { right: parent.right; bottom: parent.bottom; bottomMargin: 4 }
                            text: modelData.state === "failed" ? S.t("streams_no_response") : S.p("streams_count", parent.parent.visibleStreams.length, [parent.parent.visibleStreams.length])
                            style: Theme.labelSmall
                            color: modelData.state === "failed" ? Theme.warn : Theme.textFaint
                        }
                    }
                    Repeater {
                        model: parent.visibleStreams
                        delegate: StreamCard {
                            required property var modelData
                            width: parent.width
                            option: modelData
                            live: panel.ui && panel.ui.swarms && modelData.saved.infoHash ? panel.ui.swarms[modelData.saved.infoHash] || null : null
                            torrentsReady: panel.torrentsReady
                            canSend: panel.devices.length > 0
                            onClicked: panel.pick(modelData.saved)
                            onDownloadClicked: button => {
                                if (!panel.askWhere && panel.devices.length === 0) panel.download(modelData.saved)
                                else sendMenu.openAt(button, modelData.saved, usable)
                            }
                            onRested: if (modelData.kind === "Torrent" && usable) panel.warm(modelData.saved)
                        }
                    }
                }
            }
        }
    }

    // "Download on…": this computer (when it can) or one of the account's other devices.
    Item {
        anchors.fill: parent
        visible: sendMenu.visible
        z: 60
        // A MouseArea, not a handler: it keeps the click from reaching what is under it too.
        MouseArea { anchors.fill: parent; onClicked: sendMenu.close(); onWheel: sendMenu.close() }
    }
    Rectangle {
        id: sendMenu
        property var saved: null
        property bool here: false
        // The button's bottom right corner and its height: the menu hangs from it, kept inside the panel. Bound,
        // not set once, so it stays put when the menu's width changes (the "no other devices" note).
        property point anchor: Qt.point(0, 0)
        property real anchorHeight: 0
        function openAt(button, saved, here) {
            sendMenu.saved = saved
            sendMenu.here = here
            anchor = button.mapToItem(panel, button.width, button.height)
            anchorHeight = button.height
            visible = true
        }
        x: Math.max(8, Math.min(anchor.x - width, panel.width - width - 8))
        y: anchor.y + height + 8 > panel.height ? Math.max(8, anchor.y - anchorHeight - height) : anchor.y + 4
        function close() { visible = false }
        visible: false
        z: 61
        // As wide as the longest item, so no language's text touches the edge.
        width: Math.max(220, sendColumn.widest + 12)
        height: sendColumn.implicitHeight + 12
        radius: 12
        color: Theme.surfaceHigh
        border.color: Theme.outline
        Column {
            id: sendColumn
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 6 }
            readonly property real widest: {
                let w = Math.max(heading.implicitWidth + 20, hereItem.visible ? hereItem.implicitWidth : 0, noneYet.visible ? noneYet.width + 20 : 0)
                for (let i = 0; i < deviceItems.count; i++) w = Math.max(w, deviceItems.itemAt(i) ? deviceItems.itemAt(i).implicitWidth : 0)
                return w
            }
            Label { id: heading; x: 10; height: 30; verticalAlignment: Text.AlignVCenter; text: S.t("devices_download_on"); style: Theme.labelMedium; color: Theme.textFaint }
            SendItem {
                id: hereItem
                visible: sendMenu.here
                icon: "computer"
                text: S.t("devices_this_one")
                onClicked: { sendMenu.close(); panel.download(sendMenu.saved) }
            }
            Label {
                id: noneYet
                visible: panel.devices.length === 0
                x: 10
                width: 250
                topPadding: 4
                bottomPadding: 8
                text: S.t("devices_none_yet")
                style: Theme.bodySmall
                color: Theme.textFaint
                wrapMode: Text.WordWrap
            }
            Repeater {
                id: deviceItems
                model: panel.devices
                delegate: SendItem {
                    required property var modelData
                    icon: modelData.computer ? "computer" : "phone"
                    text: modelData.name
                    onClicked: { sendMenu.close(); panel.sendTo(modelData, sendMenu.saved) }
                }
            }
        }
    }

    Shortcut { enabled: panel.open; sequence: "Esc"; onActivated: sendMenu.visible ? sendMenu.close() : panel.dismiss() }

    component SendItem: Rectangle {
        id: item
        property string icon
        property string text
        signal clicked()
        width: parent ? parent.width : 240
        implicitWidth: itemRow.implicitWidth + 26
        height: 40
        radius: 8
        color: itemHover.hovered ? "#14FFFFFF" : "transparent"
        Row {
            id: itemRow
            anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
            spacing: 10
            Icon { name: item.icon; size: 20; anchors.verticalCenter: parent.verticalCenter }
            Label { text: item.text; style: Theme.bodyMedium; anchors.verticalCenter: parent.verticalCenter }
        }
        HoverHandler { id: itemHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: item.clicked() }
    }

    component Highlight: Rectangle {
        id: card
        property string icon
        property string title
        property string body
        property bool usable: true
        signal clicked()
        x: 20
        width: list.width - 40
        height: 64
        radius: 14
        opacity: usable ? 1 : 0.5
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "#0C3A52" }
            GradientStop { position: 1; color: "#102536" }
        }
        border.color: "#597DD3FC"
        Row {
            anchors { left: parent.left; leftMargin: 14; right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
            spacing: 12
            Icon { name: card.icon; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
            Column {
                width: parent.width - 36
                anchors.verticalCenter: parent.verticalCenter
                Label { width: parent.width; text: card.title; style: Theme.titleSmall }
                Label { width: parent.width; visible: card.body !== ""; text: card.body; style: Theme.bodySmall; color: Theme.textDim }
            }
        }
        HoverHandler { cursorShape: card.usable ? Qt.PointingHandCursor : Qt.ArrowCursor }
        TapHandler { enabled: card.usable; onTapped: card.clicked() }
    }
}
