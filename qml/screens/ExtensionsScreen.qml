import QtQuick
import Pierr

// A Suwayomi server's extensions: the stores you added by hand, and what they offer to install,
// update or remove (filtered by language or name). Pierr brings and recommends none.
Item {
    id: screen
    property string serverId

    readonly property var server: App.reading.servers.find(s => s.id === serverId) || ({})
    readonly property bool local: serverId === "local"

    // For --tour.
    function addStoreForTour(text) { ext.addStore(text) }
    function languageName(code) {
        if (code === "all" || code === "multi") return code
        const name = Qt.locale(code).nativeLanguageName
        return name && name !== "C" ? name : code
    }

    ExtensionsModel {
        id: ext
        Component.onCompleted: load(screen.serverId)
    }

    Column {
        id: top
        anchors { left: parent.left; right: parent.right; top: parent.top; topMargin: 8 }
        spacing: 14

        Item {
            x: 24
            width: parent.width - 24 - Theme.gutter
            height: 46
            RoundIconButton { id: back; icon: "back"; onClicked: Nav.back(); anchors.verticalCenter: parent.verticalCenter }
            Column {
                anchors { left: back.right; leftMargin: 16; right: actions.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                Label { width: parent.width; text: S.t("reader_extensions"); style: Theme.headlineSmall; elide: Text.ElideRight }
                Label { width: parent.width; text: screen.local ? S.t("reader_server_local") : (screen.server.name || ""); style: Theme.bodySmall; color: Theme.textFaint; elide: Text.ElideRight }
            }
            Row {
                id: actions
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                spacing: 10
                Spinner { visible: ext.loading; running: visible; width: 22; height: 22; anchors.verticalCenter: parent.verticalCenter }
                RoundIconButton { icon: "refresh"; tooltip: S.t("reader_update"); onClicked: ext.refresh() }
                PillButton { visible: screen.local; text: S.t("reader_local_remove"); icon: "delete"; onClicked: removeDialog.shown = true }
            }
        }

        Label {
            x: Theme.gutter
            width: Math.min(parent.width - 2 * Theme.gutter, 760)
            text: S.t("reader_extensions_hint")
            style: Theme.bodySmall
            color: Theme.textDim
            wrapMode: Text.WordWrap
        }

        Label {
            x: Theme.gutter
            visible: ext.error !== ""
            width: parent.width - 2 * Theme.gutter
            text: ext.error === "auth" ? S.t("reader_server_error_auth") : ext.error
            style: Theme.bodySmall
            color: Theme.warn
            wrapMode: Text.WordWrap
        }

        // Stores: the ones added, and the field to add more.
        Flow {
            x: Theme.gutter
            width: parent.width - 2 * Theme.gutter
            spacing: 8
            Repeater {
                model: ext.stores
                delegate: Rectangle {
                    id: storeChip
                    required property var modelData
                    width: storeRow.implicitWidth + 24
                    height: 40
                    radius: 20
                    color: Theme.surface
                    border.color: Theme.outline
                    Row {
                        id: storeRow
                        anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
                        spacing: 6
                        Label { text: storeChip.modelData.name || storeChip.modelData.indexUrl; style: Theme.labelLarge; anchors.verticalCenter: parent.verticalCenter }
                        RoundIconButton {
                            size: 26
                            icon: "close"
                            tooltip: storeChip.modelData.indexUrl
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: ext.removeStore(storeChip.modelData.indexUrl)
                        }
                    }
                }
            }
        }
        Row {
            x: Theme.gutter
            spacing: 10
            TextBox { id: storeUrl; width: Math.min(top.width - 2 * Theme.gutter - 200, 620); placeholder: S.t("reader_store_url"); icon: "link"; onAccepted: addStore.clicked() }
            PillButton {
                id: addStore
                anchors.verticalCenter: parent.verticalCenter
                text: S.t("reader_add_store")
                icon: "add"
                enabled: storeUrl.text.trim() !== ""
                onClicked: { ext.addStore(storeUrl.text); storeUrl.text = "" }
            }
        }

        // Filters: installed, all, or a language; and a name.
        Flow {
            x: Theme.gutter
            width: parent.width - 2 * Theme.gutter
            spacing: 8
            visible: ext.languages.length > 0
            TextBox { width: 260; height: 40; icon: "search"; placeholder: S.t("reader_filter_extensions"); onTextChanged: ext.filter = text }
            Chip { visible: ext.installedCount > 0; text: S.t("reader_installed_badge") + " · " + ext.installedCount; active: ext.language === "installed"; onClicked: ext.language = "installed" }
            Chip { text: S.t("reader_filter_all"); active: ext.language === ""; onClicked: ext.language = "" }
            Chip { text: "+18"; active: ext.showNsfw; onClicked: ext.showNsfw = !ext.showNsfw }
            Repeater {
                model: ext.languages.slice(0, 12)
                delegate: Chip {
                    required property var modelData
                    text: screen.languageName(modelData.code) + " · " + modelData.count
                    active: ext.language === modelData.code
                    onClicked: ext.language = modelData.code
                }
            }
        }
        Item { width: 1; height: 2 }
    }

    // The extensions: only the rows on screen exist, however many the stores offer.
    ListView {
        id: list
        anchors { left: parent.left; right: parent.right; top: top.bottom; bottom: parent.bottom; leftMargin: Theme.gutter; rightMargin: Theme.gutter }
        clip: true
        spacing: 8
        cacheBuffer: 600
        boundsBehavior: Flickable.StopAtBounds
        model: ext.extensions
        ScrollBar { flickable: list }
        delegate: Rectangle {
            id: extRow
            required property var modelData
            width: list.width - 14
            height: 64
            radius: 12
            color: Theme.surface
            border.color: modelData.installed ? Theme.outlineStrong : Theme.outline
            Row {
                anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
                spacing: 14
                RoundImage { width: 36; height: 36; radius: 8; source: extRow.modelData.icon; anchors.verticalCenter: parent.verticalCenter }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    Label { width: extRow.width - 360; text: extRow.modelData.name; style: Theme.titleSmall; elide: Text.ElideRight }
                    Label {
                        width: extRow.width - 360
                        text: [screen.languageName(extRow.modelData.lang), extRow.modelData.version,
                               extRow.modelData.installed ? S.t("reader_installed_badge") : "",
                               extRow.modelData.obsolete ? S.t("reader_obsolete") : ""].filter(s => s).join(" · ")
                        style: Theme.bodySmall
                        color: Theme.textFaint
                        elide: Text.ElideRight
                    }
                }
            }
            Row {
                anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                spacing: 8
                Spinner { visible: ext.busy === extRow.modelData.pkgName; running: visible; width: 22; height: 22; anchors.verticalCenter: parent.verticalCenter }
                PillButton {
                    visible: extRow.modelData.installed && extRow.modelData.hasUpdate
                    enabled: ext.busy === ""
                    text: S.t("reader_update")
                    onClicked: ext.update(extRow.modelData.pkgName)
                }
                PillButton {
                    visible: extRow.modelData.installed
                    enabled: ext.busy === ""
                    text: S.t("reader_uninstall")
                    onClicked: ext.uninstall(extRow.modelData.pkgName)
                }
                PillButton {
                    visible: !extRow.modelData.installed && !extRow.modelData.obsolete
                    enabled: ext.busy === ""
                    primary: true
                    text: S.t("reader_install")
                    onClicked: { installDialog.target = extRow.modelData; installDialog.shown = true }
                }
            }
        }
        Label {
            visible: list.count === 0 && !ext.loading
            text: ext.stores.length === 0 ? S.t("reader_no_stores") : S.t("reader_server_empty")
            style: Theme.bodyMedium
            color: Theme.textFaint
        }
    }

    // Installing runs someone else's code on the server: asked every time.
    Dialog {
        id: installDialog
        property var target: ({})
        title: S.t("reader_install_confirm_title", [target.name || ""])
        body: S.t("reader_install_confirm_body")
        confirmText: S.t("reader_install")
        onConfirmed: ext.install(target.pkgName)
    }
    Dialog {
        id: removeDialog
        title: S.t("reader_local_remove")
        body: S.t("reader_server_local")
        confirmText: S.t("reader_local_remove")
        onConfirmed: {
            App.suwayomi.uninstall()
            Nav.back()
        }
    }
}
