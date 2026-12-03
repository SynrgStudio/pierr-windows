import QtQuick
import Pierr

// Home: the hero, the Stremio, update and handoff cards, Continue watching, and the same rows as
// the Android app.
ScrollPage {
    id: home
    property int postersReady: 0
    readonly property var settings: App.settings.values

    Component.onCompleted: {
        Nav.home = home
        HomeModel.ensureLoaded()
    }

    column.spacing: 30

    Loader {
        width: parent.width
        active: HomeModel.hero.length > 0
        sourceComponent: Hero { items: HomeModel.hero }
        height: active ? 500 : 12
    }

    Loader {
        x: Theme.gutter
        width: Math.min(900, home.width - 2 * Theme.gutter)
        active: !home.settings.stremioAuthKey && !home.settings.stremioPromptDismissed
        visible: active
        sourceComponent: ConnectCard {}
    }

    Loader {
        x: Theme.gutter
        width: Math.min(900, home.width - 2 * Theme.gutter)
        active: Updater.visibleOnHome
        visible: active
        sourceComponent: UpdateCard { dismissible: true }
    }

    // Something left part-way on another device with the same Stremio account.
    Loader {
        x: Theme.gutter
        width: Math.min(900, home.width - 2 * Theme.gutter)
        active: !!App.handoff
        visible: active
        sourceComponent: HandoffCard { entry: App.handoff }
    }

    Column {
        width: parent.width
        spacing: 14
        visible: App.progress.continueWatching.length > 0
        SectionTitle { text: S.t("home_continue_watching") }
        HRow {
            rowHeight: 222
            arrowCenter: 84
            model: App.progress.continueWatching
            delegate: ContinueCard {
                required property var modelData
                entry: modelData
                onClicked: Nav.resume(modelData)
                onRemoved: App.removeFromContinue(modelData)
            }
        }
    }

    Repeater {
        model: HomeModel.loaded ? 0 : 3
        delegate: Column {
            x: Theme.gutter
            spacing: 14
            Rectangle { width: 220; height: 22; radius: 6; color: Theme.surface }
            Row {
                spacing: 16
                Repeater {
                    model: 8
                    delegate: Rectangle { width: 168; height: 252; radius: 12; color: Theme.surface }
                }
            }
        }
    }

    Repeater {
        model: HomeModel.rows
        delegate: Column {
            required property var modelData
            width: home.width
            spacing: 14
            SectionTitle { text: S.t(modelData.titleKey) }
            HRow {
                model: modelData.items
                delegate: PosterCard {
                    required property var modelData
                    item: modelData
                    onClicked: Nav.open(modelData)
                    onRested: Nav.prefetch(modelData)
                    onLoaded: home.postersReady++
                }
            }
        }
    }

    // Trending titles, one at a time: backdrop, logo, Play and Details. Advances by itself unless
    // the mouse is on it.
    component Hero: Item {
        id: hero
        property var items: []
        property int index: 0
        readonly property var current: items[Math.min(index, items.length - 1)]
        height: 500

        Timer {
            interval: 8000
            running: !heroHover.hovered && hero.items.length > 1
            repeat: true
            onTriggered: hero.index = (hero.index + 1) % hero.items.length
        }
        HoverHandler { id: heroHover }

        Repeater {
            model: hero.items
            delegate: Item {
                required property var modelData
                required property int index
                anchors.fill: parent
                opacity: index === hero.index ? 1 : 0
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: 600; easing.type: Easing.InOutQuad } }

                Image {
                    anchors.fill: parent
                    source: Theme.img(modelData.item.backdropPath, "w1280")
                    // Decoded once at its own size: resizing the window never reloads it.
                    sourceSize.width: 1280
                    fillMode: Image.PreserveAspectCrop
                    verticalAlignment: Image.AlignTop
                    asynchronous: true
                    smooth: true
                    mipmap: true
                }
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: Qt.rgba(0.027, 0.031, 0.043, 0.95) }
                        GradientStop { position: 0.45; color: Qt.rgba(0.027, 0.031, 0.043, 0.45) }
                        GradientStop { position: 0.8; color: "transparent" }
                    }
                }
                Rectangle {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: parent.height * 0.4
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "transparent" }
                        GradientStop { position: 1.0; color: Theme.bg }
                    }
                }
                Column {
                    anchors { left: parent.left; leftMargin: Theme.gutter; bottom: parent.bottom; bottomMargin: 44 }
                    width: Math.min(600, parent.width * 0.55)
                    spacing: 12
                    Image {
                        id: logo
                        source: modelData.logoPath ? Theme.img(modelData.logoPath, "w500") : ""
                        sourceSize.height: 240
                        height: 120
                        width: Math.min(400, implicitWidth * height / Math.max(1, implicitHeight))
                        fillMode: Image.PreserveAspectFit
                        horizontalAlignment: Image.AlignLeft
                        verticalAlignment: Image.AlignBottom
                        asynchronous: true
                        visible: status === Image.Ready
                    }
                    Label {
                        visible: !logo.visible
                        width: parent.width
                        text: modelData.item.title
                        style: Theme.displaySmall
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                    }
                    Label {
                        text: [S.t(modelData.item.type === "Movie" ? "home_type_movie" : "home_type_series"), modelData.item.year]
                              .concat(modelData.genres).filter(s => s).join("  ·  ")
                        style: Theme.labelLarge
                        color: Theme.textDim
                    }
                    Label {
                        visible: text !== ""
                        width: parent.width
                        text: modelData.item.overview || ""
                        style: Theme.bodyMedium
                        color: Theme.textDim
                        wrapMode: Text.WordWrap
                        maximumLineCount: 3
                        lineHeight: 1.25
                    }
                    Item { width: 1; height: 6 }
                    Row {
                        spacing: 10
                        PillButton {
                            text: S.t("home_play")
                            icon: "play"
                            primary: true
                            onClicked: {
                                Nav.prefetch(modelData.item)
                                App.rememberPreview(modelData.item)
                                Nav.push("Detail", { mediaType: modelData.item.type, tmdbId: modelData.item.id, autoplay: true })
                            }
                        }
                        PillButton {
                            text: S.t("home_details")
                            icon: "info"
                            onClicked: Nav.open(modelData.item)
                        }
                    }
                }
            }
        }

        Row {
            anchors { right: parent.right; rightMargin: Theme.gutter; bottom: parent.bottom; bottomMargin: 52 }
            spacing: 8
            Repeater {
                model: hero.items.length
                delegate: Rectangle {
                    required property int index
                    width: index === hero.index ? 22 : 8
                    height: 8
                    radius: 4
                    color: index === hero.index ? Theme.accent : "#66FFFFFF"
                    Behavior on width { NumberAnimation { duration: 200 } }
                    TapHandler { onTapped: hero.index = index }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
    }

    component HandoffCard: Rectangle {
        id: handoffCard
        property var entry
        objectName: "handoffCard"
        height: handoffRow.implicitHeight + 36
        radius: 18
        color: Theme.surface
        border.color: Theme.outline
        border.width: 1
        Row {
            id: handoffRow
            anchors { fill: parent; margins: 18 }
            spacing: 16
            RoundImage {
                id: handoffThumb
                anchors.verticalCenter: parent.verticalCenter
                width: 128
                height: 72
                radius: 10
                source: handoffCard.entry.still ? Theme.img(handoffCard.entry.still, "w300") : Theme.img(handoffCard.entry.backdrop, "w300")
            }
            Column {
                width: parent.width - handoffThumb.width - handoffActions.width - 32
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                Label { text: S.t("home_handoff_title"); style: Theme.titleMedium; width: parent.width }
                Label {
                    width: parent.width
                    text: S.t("home_handoff_body", [handoffCard.entry.label])
                    style: Theme.bodyMedium
                    color: Theme.textDim
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                }
            }
            Row {
                id: handoffActions
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                PillButton { text: S.t("home_handoff_action"); icon: "play"; primary: true; onClicked: Nav.resume(handoffCard.entry) }
                PillButton { text: S.t("common_not_now"); onClicked: App.dismissHandoff(handoffCard.entry.key) }
            }
        }
    }

    component ConnectCard: Rectangle {
        height: connectRow.implicitHeight + 44
        radius: 18
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "#0C3A52" }
            GradientStop { position: 1; color: "#102536" }
        }
        Row {
            id: connectRow
            anchors { fill: parent; margins: 22 }
            spacing: 16
            Column {
                width: parent.width - actions.width - 16
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                Label { text: S.t("home_connect_title"); style: Theme.titleLarge; width: parent.width }
                Label {
                    width: parent.width
                    text: S.t("desktop_connect_body")
                    style: Theme.bodyMedium
                    color: Theme.textDim
                    wrapMode: Text.WordWrap
                }
            }
            Row {
                id: actions
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                PillButton { text: S.t("home_connect_action"); primary: true; onClicked: Nav.select("settings") }
                PillButton { text: S.t("common_not_now"); onClicked: App.settings.set("stremioPromptDismissed", true) }
            }
        }
    }
}
