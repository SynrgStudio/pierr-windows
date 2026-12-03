import QtQuick
import Pierr

// The servers you added: open one, manage a Suwayomi's extensions, take one out, or add another.
ScrollPage {
    id: page
    readonly property var servers: App.reading.servers

    column.spacing: 20

    Item { width: 1; height: 8 }

    Item {
        x: 24
        width: page.width - 24 - Theme.gutter
        height: 46
        RoundIconButton { id: back; icon: "back"; onClicked: Nav.back(); anchors.verticalCenter: parent.verticalCenter }
        Label {
            anchors { left: back.right; leftMargin: 16; verticalCenter: parent.verticalCenter }
            text: S.t("reader_servers")
            style: Theme.headlineSmall
        }
        PillButton {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            text: S.t("reader_add_server")
            icon: "add"
            onClicked: serverDialog.open()
        }
    }

    Label {
        x: Theme.gutter
        width: Math.min(page.width - 2 * Theme.gutter, 760)
        text: S.t("reader_servers_hint")
        style: Theme.bodySmall
        color: Theme.textDim
        wrapMode: Text.WordWrap
    }

    Flow {
        x: Theme.gutter
        width: page.width - 2 * Theme.gutter
        spacing: 12
        Repeater {
            model: page.servers
            delegate: Rectangle {
                id: serverCard
                required property var modelData
                width: 340
                height: 76
                radius: 14
                color: serverHover.hovered ? Theme.surfaceHigh : Theme.surface
                border.color: serverHover.hovered ? Theme.accent : Theme.outline
                Row {
                    anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
                    spacing: 12
                    Icon { name: "cloud"; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                    Column {
                        width: 220
                        anchors.verticalCenter: parent.verticalCenter
                        Label {
                            width: parent.width
                            text: serverCard.modelData.id === "local" ? S.t("reader_server_local") : serverCard.modelData.name
                            style: Theme.titleSmall
                            elide: Text.ElideRight
                        }
                        Label { width: parent.width; text: serverCard.modelData.url; style: Theme.bodySmall; color: Theme.textFaint; elide: Text.ElideMiddle }
                    }
                }
                Row {
                    anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                    spacing: 4
                    RoundIconButton {
                        visible: serverCard.modelData.kind === "suwayomi"
                        size: 34
                        icon: "tune"
                        tooltip: S.t("reader_extensions")
                        onClicked: Nav.push("Extensions", { serverId: serverCard.modelData.id })
                    }
                    RoundIconButton {
                        // The one on this computer is removed from its extensions screen.
                        visible: serverCard.modelData.id !== "local"
                        size: 34
                        icon: "close"
                        tooltip: S.t("common_remove")
                        onClicked: App.reading.removeServer(serverCard.modelData.id)
                    }
                }
                HoverHandler { id: serverHover; cursorShape: Qt.PointingHandCursor }
                // A Suwayomi opens on its sources; an OPDS catalog on its root.
                TapHandler {
                    onTapped: serverCard.modelData.kind === "suwayomi" ? Nav.push("Sources", { serverId: serverCard.modelData.id })
                                                                       : Nav.push("Opds", { serverId: serverCard.modelData.id })
                }
            }
        }
    }

    AddServerDialog { id: serverDialog; parent: page }
}
