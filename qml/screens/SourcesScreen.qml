import QtQuick
import Pierr

// Explore one Suwayomi server: its sources (the extensions installed), and a search across all of them.
ScrollPage {
    id: page
    property string serverId

    readonly property var server: App.reading.servers.find(s => s.id === serverId) || ({})

    column.spacing: 20

    // Back from installing extensions: the sources again.
    onVisibleChanged: if (visible) sources.reload()

    Item { width: 1; height: 8 }

    Item {
        x: 24
        width: page.width - 24 - Theme.gutter
        height: 46
        RoundIconButton { id: back; icon: "back"; onClicked: Nav.back(); anchors.verticalCenter: parent.verticalCenter }
        Column {
            anchors { left: back.right; leftMargin: 16; right: extButton.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
            Label { width: parent.width; text: S.t("reader_explore"); style: Theme.headlineSmall; elide: Text.ElideRight }
            Label { width: parent.width; text: page.serverId === "local" ? S.t("reader_server_local") : (page.server.name || ""); style: Theme.bodySmall; color: Theme.textFaint; elide: Text.ElideRight }
        }
        PillButton {
            id: extButton
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            text: S.t("reader_extensions")
            icon: "tune"
            onClicked: Nav.push("Extensions", { serverId: page.serverId })
        }
    }

    SourcesPanel {
        id: sources
        width: page.width
        serverId: page.serverId
    }

    Item {
        visible: !sources.loading && !sources.hasSources
        width: page.width
        height: 260
        CenteredMessage {
            title: sources.error === "" ? S.t("reader_no_sources") : (sources.error === "auth" ? S.t("reader_server_error_auth") : S.t("reader_server_error", [sources.error]))
            actionText: sources.error === "" ? S.t("reader_extensions") : S.t("common_retry")
            onAction: sources.error === "" ? Nav.push("Extensions", { serverId: page.serverId }) : sources.reload()
        }
    }
}
