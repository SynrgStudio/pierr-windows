import QtQuick
import Pierr

// The side bar and the open screen. Each tab keeps its own history (screens stay alive under the
// one on top); Back goes up it, choosing the open tab again goes back to its start.
Item {
    id: shell
    readonly property var tabs: [
        { key: "home", icon: "home", label: "nav_home", screen: "Home" },
        { key: "search", icon: "search", label: "nav_search", screen: "Search" },
        { key: "continue", icon: "history", label: "nav_continue", screen: "Continue" },
        { key: "library", icon: "bookmark", label: "nav_library", screen: "Library" },
        { key: "downloads", icon: "download", label: "nav_downloads", screen: "Downloads" },
        { key: "read", icon: "book", label: "nav_read", screen: "Read" },
        { key: "settings", icon: "settings", label: "nav_settings", screen: "Settings" },
    ]
    property string tab: "home"
    readonly property var current: stacks.itemAt(tabIndex(tab))

    function tabIndex(key) { return tabs.findIndex(t => t.key === key) }
    function select(key) {
        if (key === tab) {
            const stack = stacks.itemAt(tabIndex(key))
            while (stack.model.count > 1) stack.model.remove(stack.model.count - 1)
        } else {
            tab = key
        }
    }
    function push(screen, props) {
        const stack = stacks.itemAt(tabIndex(tab))
        stack.model.append({ screen: screen, props: JSON.stringify(props) })
    }
    /** The screen on top of the open tab. */
    function topScreen() {
        const stack = stacks.itemAt(tabIndex(tab))
        for (let i = stack.children.length - 1; i >= 0; --i) {
            const c = stack.children[i]
            if (c.visible && c.item) return c.item
        }
        return null
    }
    function back() {
        const stack = stacks.itemAt(tabIndex(tab))
        if (stack.model.count <= 1) return false
        stack.model.remove(stack.model.count - 1)
        return true
    }

    Component.onCompleted: Nav.shell = shell

    Rectangle {
        id: sidebar
        width: 92
        anchors { top: parent.top; bottom: parent.bottom; left: parent.left }
        color: Theme.bg
        z: 2

        Column {
            anchors { top: parent.top; topMargin: 28; horizontalCenter: parent.horizontalCenter }
            spacing: 6
            Repeater {
                model: shell.tabs.filter(t => t.key !== "settings")
                delegate: SideItem {
                    required property var modelData
                    tab: modelData
                    selected: shell.tab === modelData.key
                    count: modelData.key === "downloads" ? App.downloads.items.filter(d => d.active).length : 0
                    onClicked: shell.select(modelData.key)
                }
            }
        }
        SideItem {
            anchors { bottom: parent.bottom; bottomMargin: 20; horizontalCenter: parent.horizontalCenter }
            tab: shell.tabs[shell.tabIndex("settings")]
            selected: shell.tab === "settings"
            onClicked: shell.select("settings")
        }
    }

    Item {
        id: area
        anchors { top: parent.top; bottom: parent.bottom; left: sidebar.right; right: parent.right }
        clip: true

        Repeater {
            id: stacks
            model: shell.tabs
            delegate: Item {
                id: stack
                required property var modelData
                required property int index
                property alias model: entries
                anchors.fill: parent
                visible: shell.tab === modelData.key

                ListModel {
                    id: entries
                    Component.onCompleted: append({ screen: stack.modelData.screen, props: "{}" })
                }
                Repeater {
                    model: entries
                    delegate: Loader {
                        id: page
                        required property string screen
                        required property string props
                        required property int index
                        anchors.fill: parent
                        // Screens under the top one stay alive (their state and scroll), unseen.
                        visible: index === entries.count - 1
                        asynchronous: false
                        Component.onCompleted: setSource(Qt.resolvedUrl("screens/" + screen + "Screen.qml"), JSON.parse(props))
                    }
                }
            }
        }
    }

    // The mouse's back button, Esc and Alt+Left go back.
    TapHandler {
        acceptedButtons: Qt.BackButton
        onTapped: shell.back()
    }
    Shortcut { sequences: ["Alt+Left", "Esc"]; onActivated: shell.back() }
    Shortcut { sequence: "Ctrl+F"; onActivated: shell.select("search") }

    component SideItem: Rectangle {
        id: item
        property var tab
        property bool selected: false
        /** A number on the icon: what is downloading. */
        property int count: 0
        signal clicked()
        readonly property color tint: selected ? Theme.accent : (hover.hovered ? Theme.text : Theme.textFaint)
        width: 76
        height: 62
        radius: 14
        color: selected ? Theme.surfaceHigh : (hover.hovered ? Theme.surface : "transparent")
        Behavior on color { ColorAnimation { duration: 120 } }
        Column {
            anchors.centerIn: parent
            spacing: 4
            Icon {
                anchors.horizontalCenter: parent.horizontalCenter
                name: item.tab.icon
                color: item.tint
                Rectangle {
                    visible: item.count > 0
                    x: parent.width - 6
                    y: -5
                    width: Math.max(16, countLabel.implicitWidth + 8)
                    height: 16
                    radius: 8
                    color: Theme.accent
                    Label {
                        id: countLabel
                        anchors.centerIn: parent
                        text: item.count
                        style: Theme.labelSmall
                        color: Theme.accentInk
                    }
                }
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: S.t(item.tab.label)
                style: Theme.labelSmall
                color: item.tint
            }
        }
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: item.clicked() }
    }
}
