import QtQuick
import Pierr

// An actor's or director's page: photo, facts and biography, best known for, and everything
// they were in.
Item {
    id: screen
    property string name
    property int personId: -1
    property string photo
    property string titleImdb
    // Unused here (the shell passes the same set to every screen).
    property string mediaType
    property int tmdbId
    property bool autoplay
    property int season: -1

    PersonModel {
        id: pm
        name: screen.name
        personId: screen.personId
        photo: screen.photo
        titleImdb: screen.titleImdb
    }

    readonly property int side: 48
    readonly property int columns: Math.max(1, Math.floor((width - 2 * side + 16) / (150 + 16)))
    readonly property real cell: (width - 2 * side - (columns - 1) * 16) / columns

    ScrollPage {
        id: page
        anchors.fill: parent
        bottomPadding: 48

        Row {
            x: screen.side
            topPadding: 72
            bottomPadding: 12
            spacing: 32
            Item {
                width: 168; height: 168
                RoundImage {
                    anchors.fill: parent
                    radius: 84
                    source: pm.person.profilePath ? Theme.img(pm.person.profilePath, "h632") : ""
                }
                Icon { visible: !pm.person.profilePath; anchors.centerIn: parent; name: "person"; size: 64; color: Theme.textFaint }
            }
            Column {
                width: Math.min(820, page.width - 2 * screen.side - 200)
                spacing: 6
                Label { width: parent.width; text: pm.person.name; style: Theme.displaySmall; wrapMode: Text.WordWrap }
                Label { visible: text !== ""; text: pm.facts; style: Theme.labelLarge; color: Theme.textDim; width: parent.width; wrapMode: Text.WordWrap }
                Label {
                    id: bio
                    property bool expanded: false
                    visible: !!pm.person.biography
                    topPadding: 8
                    width: parent.width
                    text: pm.person.biography || ""
                    style: Theme.bodyMedium
                    color: Theme.textDim
                    wrapMode: Text.WordWrap
                    maximumLineCount: expanded ? 1000 : 6
                    lineHeight: 1.2
                    TapHandler { onTapped: bio.expanded = !bio.expanded }
                }
            }
        }

        Column {
            visible: pm.knownFor.length > 0
            width: page.width
            topPadding: 8
            spacing: 14
            Label { x: screen.side; text: S.t("person_known_for"); style: Theme.titleLarge }
            HRow {
                gutter: screen.side
                rowHeight: 255
                arrowCenter: 112
                model: pm.knownFor
                delegate: PosterCard {
                    required property var modelData
                    item: modelData
                    cardWidth: 150
                    caption: modelData.year || modelData.title
                    onClicked: Nav.open(modelData)
                    onRested: Nav.prefetch(modelData)
                    Component.onCompleted: pm.resolve(modelData)
                }
            }
        }

        Label {
            visible: pm.credits.length > 0
            x: screen.side
            topPadding: 24
            bottomPadding: 14
            text: S.t("person_filmography")
            style: Theme.titleLarge
        }
        Flow {
            x: screen.side
            width: page.width - 2 * screen.side
            spacing: 16
            Repeater {
                model: pm.credits
                delegate: Item {
                    required property var modelData
                    width: screen.cell
                    height: Math.round(screen.cell * 1.5) + 48
                    PosterCard {
                        item: modelData
                        cardWidth: screen.cell
                        caption: modelData.year || modelData.title
                        onClicked: Nav.open(modelData)
                        onRested: Nav.prefetch(modelData)
                        Component.onCompleted: pm.resolve(modelData)
                    }
                }
            }
        }

        Item {
            width: page.width
            height: 120
            visible: pm.loading
            Spinner { anchors.centerIn: parent; running: pm.loading }
        }
        Item {
            width: page.width
            height: 240
            visible: !pm.loading && pm.error !== ""
            CenteredMessage { title: S.t("person_error"); body: pm.error; actionText: S.t("common_retry"); onAction: pm.load() }
        }
        Label {
            visible: !pm.loading && pm.error === "" && pm.credits.length === 0
            width: page.width
            topPadding: 24
            text: S.t("person_empty")
            style: Theme.bodyMedium
            color: Theme.textDim
            horizontalAlignment: Text.AlignHCenter
        }
    }

    RoundIconButton { x: 20; y: 18; icon: "back"; onClicked: Nav.back() }
}
