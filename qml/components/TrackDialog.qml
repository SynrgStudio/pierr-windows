import QtQuick
import Pierr

// Matching a series of the reader with its AniList entry: a search, prefilled with its title, and
// the entry it goes with now (with the way to stop).
Dialog {
    id: dialog
    property string seriesKey
    property string seriesTitle
    readonly property var current: { App.tracking.user; App.reading.continueReading; return App.tracking.trackOf(seriesKey) }
    readonly property bool tracked: !!current.mediaId

    function open() {
        query.text = seriesTitle
        App.tracking.search(seriesTitle)
        shown = true
    }

    title: S.t("tracking_title")
    body: S.t("tracking_body")
    confirmText: S.t("tracking_untrack")
    confirmEnabled: tracked
    cancelText: S.t("common_close")
    onConfirmed: App.tracking.untrack(seriesKey)

    Label {
        visible: dialog.tracked
        width: parent.width
        text: "✓ " + (dialog.current.title || "") + " · " + S.t("tracking_progress", [dialog.current.progress || 0])
        style: Theme.titleSmall
        color: Theme.accent
        elide: Text.ElideRight
    }
    TextBox {
        id: query
        width: parent.width
        icon: "search"
        placeholder: S.t("tracking_search")
        onAccepted: App.tracking.search(text)
    }
    Spinner { visible: App.tracking.searching; running: visible; width: 28; height: 28; anchors.horizontalCenter: parent.horizontalCenter }
    Label {
        visible: !App.tracking.searching && App.tracking.results.length === 0
        text: S.t("tracking_none")
        style: Theme.bodyMedium
        color: Theme.textDim
    }
    Flickable {
        visible: !App.tracking.searching && App.tracking.results.length > 0
        width: parent.width
        height: Math.min(results.implicitHeight, 320)
        contentHeight: results.implicitHeight
        clip: true
        Column {
            id: results
            width: parent.width
            spacing: 6
            Repeater {
                model: App.tracking.results
                delegate: Rectangle {
                    id: result
                    required property var modelData
                    readonly property bool chosen: dialog.current.mediaId === modelData.id
                    width: results.width
                    height: 64
                    radius: 12
                    color: hover.hovered ? Theme.surfaceHigh : "transparent"
                    border.color: chosen ? Theme.accent : Theme.outline
                    Row {
                        anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter }
                        spacing: 12
                        RoundImage { width: 36; height: 52; radius: 6; source: result.modelData.cover }
                        Column {
                            width: result.width - 72
                            anchors.verticalCenter: parent.verticalCenter
                            Label { width: parent.width; text: result.modelData.title; style: Theme.titleSmall; elide: Text.ElideRight }
                            Label {
                                width: parent.width
                                text: [result.modelData.english !== result.modelData.title ? result.modelData.english : "", result.modelData.format,
                                       result.modelData.year || "", result.modelData.chapters ? S.t("tracking_chapters", [result.modelData.chapters]) : ""]
                                      .filter(x => !!x).join(" · ")
                                style: Theme.bodySmall
                                color: Theme.textFaint
                                elide: Text.ElideRight
                            }
                        }
                    }
                    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        onTapped: {
                            App.tracking.track(dialog.seriesKey, result.modelData)
                            dialog.shown = false
                        }
                    }
                }
            }
        }
    }
}
