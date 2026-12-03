import QtQuick
import Pierr

// A new version: what it is and the button that installs it; or how the install is going.
Rectangle {
    id: card
    property bool dismissible: false
    height: column.implicitHeight + 32
    radius: 14
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0; color: "#0C3A52" }
        GradientStop { position: 1; color: "#102536" }
    }
    readonly property var release: Updater.release

    Column {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
        spacing: 8
        Label {
            width: parent.width
            style: Theme.titleMedium
            wrapMode: Text.WordWrap
            text: Updater.state === "available" ? S.t("update_available", [card.release.version])
                : Updater.state === "downloading" ? S.t("desktop_update_downloading", [card.release.version])
                : Updater.state === "installing" ? S.t("desktop_update_installing", [card.release.version])
                : S.t("update_failed")
        }
        Label {
            visible: Updater.state === "available" && !!card.release.notes
            width: parent.width
            text: (card.release.notes || "").slice(0, 600)
            style: Theme.bodySmall
            color: Theme.textDim
            wrapMode: Text.WordWrap
            maximumLineCount: 6
        }
        Label { visible: Updater.state === "failed"; width: parent.width; text: Updater.message; style: Theme.bodySmall; color: Theme.textDim; wrapMode: Text.WordWrap }
        Rectangle {
            visible: Updater.state === "downloading"
            width: parent.width
            height: 4
            radius: 2
            color: "#33FFFFFF"
            Rectangle { width: parent.width * Updater.fraction; height: parent.height; radius: 2; color: Theme.accent }
        }
        Row {
            visible: Updater.state === "available" || Updater.state === "failed"
            spacing: 8
            topPadding: 4
            PillButton { text: S.t(Updater.state === "failed" ? "common_retry" : "update_action"); icon: Updater.state === "failed" ? "refresh" : "download"; primary: Updater.state !== "failed"; onClicked: Updater.install() }
            PillButton { visible: card.dismissible && Updater.state === "available"; text: S.t("common_not_now"); onClicked: Updater.dismiss() }
        }
        Label { visible: Updater.state === "available"; width: parent.width; text: S.t("desktop_update_hint"); style: Theme.bodySmall; color: Theme.textFaint; wrapMode: Text.WordWrap }
    }
}
