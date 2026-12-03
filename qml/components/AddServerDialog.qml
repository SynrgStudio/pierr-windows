import QtQuick
import Pierr

// Adding a server: an OPDS catalog, a Suwayomi server, or Suwayomi on this computer (installed by
// Pierr), with its sign-in if it has one.
Dialog {
    id: dialog
    property string kind: "opds"
    function open(choice) {
        kind = choice || "opds"
        nameBox.text = ""; urlBox.text = ""; userBox.text = ""; passwordBox.text = ""
        shown = true
    }
    title: S.t("reader_add_server")
    body: S.t("reader_servers_hint")
    confirmText: kind === "local" ? S.t("reader_local_install") : S.t("reader_save")
    confirmEnabled: kind === "local" ? App.suwayomi.state === "absent" || App.suwayomi.state === "failed" : urlBox.text.trim() !== ""
    onConfirmed: {
        if (kind === "local") { App.suwayomi.install(); return }
        const id = App.reading.addServer({ kind: kind, name: nameBox.text, url: urlBox.text, user: userBox.text, password: passwordBox.text })
        Nav.push(kind === "suwayomi" ? "Sources" : "Opds", { serverId: id })
    }
    Flow {
        width: parent.width
        spacing: 8
        Chip { text: S.t("reader_server_opds"); active: dialog.kind === "opds"; onClicked: dialog.kind = "opds" }
        Chip { text: S.t("reader_server_suwayomi"); active: dialog.kind === "suwayomi"; onClicked: dialog.kind = "suwayomi" }
        Chip { text: S.t("reader_server_local"); active: dialog.kind === "local"; onClicked: dialog.kind = "local" }
    }
    Label {
        visible: dialog.kind === "local"
        width: parent.width
        text: S.t("reader_local_hint", [App.suwayomi.downloadMb])
        style: Theme.bodyMedium
        color: Theme.textDim
        wrapMode: Text.WordWrap
    }
    TextBox { id: urlBox; width: parent.width; visible: dialog.kind !== "local"; placeholder: S.t("reader_server_url"); icon: "link" }
    Label {
        visible: dialog.kind !== "local"
        width: parent.width
        text: S.t(dialog.kind === "opds" ? "reader_server_url_hint_opds" : "reader_server_url_hint_suwayomi")
        style: Theme.bodySmall
        color: Theme.textFaint
        wrapMode: Text.WordWrap
    }
    TextBox { id: nameBox; width: parent.width; visible: dialog.kind !== "local"; placeholder: S.t("reader_server_name") }
    TextBox { id: userBox; width: parent.width; visible: dialog.kind !== "local"; placeholder: S.t("reader_server_user"); icon: "person" }
    TextBox { id: passwordBox; width: parent.width; visible: dialog.kind !== "local"; placeholder: S.t("reader_server_password"); password: true }
}
