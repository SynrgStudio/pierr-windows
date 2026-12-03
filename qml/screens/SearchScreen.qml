import QtQuick
import Pierr

// Search: results as you type; trending titles while the box is empty.
Item {
    id: screen

    SearchModel {
        id: search
        onOpenItem: item => Nav.open(item)
    }

    TextBox {
        id: box
        x: Theme.gutter
        y: 28
        width: Math.min(720, screen.width - 2 * Theme.gutter)
        icon: "search"
        placeholder: S.t("search_hint")
        onTextChanged: search.query = text
        Component.onCompleted: input.forceActiveFocus()
    }
    // Typing anywhere on the screen goes to the box.
    onVisibleChanged: if (visible) box.input.forceActiveFocus()

    Label {
        id: heading
        x: Theme.gutter
        anchors { top: box.bottom; topMargin: 24 }
        style: Theme.titleLarge
        text: search.searching ? S.t("search_searching")
            : search.trending ? S.t("search_trending")
            : search.resultsQuery !== "" && search.items.length === 0 ? S.t("search_no_results", [search.resultsQuery])
            : search.resultsQuery !== "" ? S.t("search_results") : ""
    }

    GridView {
        id: grid
        anchors { top: heading.bottom; topMargin: 14; left: parent.left; right: parent.right; bottom: parent.bottom }
        leftMargin: Theme.gutter
        rightMargin: Theme.gutter
        bottomMargin: 40
        clip: true
        // As many 168 px columns as fit, spread evenly.
        readonly property int columns: Math.max(1, Math.floor((width - 2 * Theme.gutter + 16) / (168 + 16)))
        cellWidth: (width - 2 * Theme.gutter) / columns
        cellHeight: 252 + 28 + 22
        model: search.items
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        delegate: Item {
            required property var modelData
            width: grid.cellWidth
            height: grid.cellHeight
            PosterCard {
                item: modelData
                onClicked: search.open(modelData)
                onRested: if (modelData.id !== 0) Nav.prefetch(modelData)
            }
        }
        ScrollBar { flickable: grid }
    }
}
