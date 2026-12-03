import QtQuick
import Pierr

// Your stats: time watched, finished titles, by month and the most watched.
Item {
    id: screen
    property string mediaType
    property int tmdbId
    property bool autoplay
    property int season: -1

    StatsModel { id: stats }

    // Zero takes the plural form ("0 movies"); Portuguese would otherwise pick the singular for it.
    function count(n) { return n === 0 ? 2 : n }
    readonly property bool empty: stats.seconds === 0 && stats.movies === 0 && stats.episodes === 0
    readonly property int contentWidth: Math.min(1100, width - 2 * Theme.gutter)

    ScrollPage {
        anchors.fill: parent
        column.spacing: 0

        Item {
            x: 20
            width: screen.width - 20 - Theme.gutter
            height: 82
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 14
                RoundIconButton { icon: "back"; onClicked: Nav.back(); anchors.verticalCenter: parent.verticalCenter }
                Label { text: S.t("stats_title"); style: Theme.headlineMedium; anchors.verticalCenter: parent.verticalCenter }
            }
            Rectangle {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                width: toggles.implicitWidth + 6
                height: 42
                radius: 12
                color: Theme.surfaceHigh
                Row {
                    id: toggles
                    anchors.centerIn: parent
                    spacing: 3
                    Repeater {
                        model: [[false, S.t("stats_this_year", [stats.year])], [true, S.t("stats_all_time")]]
                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool active: stats.allTime === modelData[0]
                            width: toggleLabel.implicitWidth + 32
                            height: 36
                            radius: 10
                            color: active ? Theme.surfaceHighest : Theme.surfaceHigh
                            Label { id: toggleLabel; anchors.centerIn: parent; text: modelData[1]; style: Theme.labelLarge; color: parent.active ? Theme.accent : Theme.textDim }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: stats.allTime = modelData[0] }
                        }
                    }
                }
            }
        }

        Item {
            visible: screen.empty
            width: screen.width
            height: 320
            CenteredMessage { title: S.t("stats_empty_title"); body: S.t("stats_empty_body") }
        }

        Column {
            visible: !screen.empty
            x: Theme.gutter
            width: screen.contentWidth
            topPadding: 24
            spacing: 14
            Row {
                width: parent.width
                spacing: 12
                readonly property real unit: (width - 36) / 4.4
                BigNumber { width: parent.unit * 1.4; value: stats.formatTime(stats.seconds); label: S.t("stats_time") }
                BigNumber { width: parent.unit; value: stats.movies; label: S.p("stats_movies", screen.count(stats.movies)) }
                BigNumber { width: parent.unit; value: stats.episodes; label: S.p("stats_episodes", screen.count(stats.episodes)) }
                BigNumber { width: parent.unit; value: stats.series; label: S.p("stats_series", screen.count(stats.series)) }
            }
            Label { visible: stats.busiestDay !== ""; text: S.t("stats_busiest_day", [stats.busiestDay]); style: Theme.bodyMedium; color: Theme.textDim }

            // Twelve bars, January to December, the tallest one full height.
            Column {
                readonly property real max: Math.max(1, ...stats.months.map(m => m))
                visible: stats.months.length === 12 && stats.months.some(m => m > 0)
                width: parent.width
                topPadding: 14
                spacing: 12
                Label { text: S.t("stats_by_month"); style: Theme.titleLarge }
                Row {
                    id: bars
                    width: parent.width
                    height: 160
                    spacing: 10
                    readonly property real bar: (width - 110) / 12
                    readonly property int current: new Date().getMonth()
                    Repeater {
                        model: stats.months
                        delegate: Rectangle {
                            required property real modelData
                            required property int index
                            width: bars.bar
                            height: bars.height
                            radius: 5
                            color: Theme.surfaceHigh
                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                height: parent.height * modelData / parent.parent.parent.max
                                radius: 5
                                color: index === bars.current ? Theme.accent : Qt.rgba(0.49, 0.83, 0.99, 0.45)
                            }
                        }
                    }
                }
                Row {
                    spacing: 10
                    Repeater {
                        model: stats.monthNames
                        delegate: Label {
                            required property string modelData
                            required property int index
                            width: bars.bar
                            horizontalAlignment: Text.AlignHCenter
                            text: modelData
                            style: Theme.labelSmall
                            color: index === bars.current ? Theme.accent : Theme.textFaint
                        }
                    }
                }
            }

            Label { visible: stats.top.length > 0; topPadding: 14; text: S.t("stats_top"); style: Theme.titleLarge }
            Repeater {
                model: stats.top
                delegate: Rectangle {
                    required property var modelData
                    width: Math.min(900, screen.contentWidth)
                    height: 84
                    radius: 12
                    color: topHover.hovered ? Theme.surface : "transparent"
                    Row {
                        anchors { left: parent.left; leftMargin: 4; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                        spacing: 14
                        RoundImage { width: 48; height: 72; radius: 6; source: modelData.poster ? Theme.img(modelData.poster, "w154") : "" }
                        Label { width: parent.width - 48 - 28 - time.width; anchors.verticalCenter: parent.verticalCenter; text: modelData.title; style: Theme.titleMedium; wrapMode: Text.WordWrap; maximumLineCount: 2 }
                        Label { id: time; anchors.verticalCenter: parent.verticalCenter; text: stats.formatTime(modelData.seconds); style: Theme.labelLarge; color: Theme.accent }
                    }
                    HoverHandler { id: topHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: Nav.open({ id: modelData.tmdbId, type: modelData.type, title: modelData.title, posterPath: modelData.poster }) }
                }
            }
            Label { width: Math.min(900, screen.contentWidth); topPadding: 14; text: S.t("stats_note"); style: Theme.bodySmall; color: Theme.textFaint; wrapMode: Text.WordWrap }
        }
    }

    component BigNumber: Rectangle {
        property var value
        property string label
        height: 92
        radius: 16
        color: Theme.surface
        border.color: Theme.outline
        Column {
            anchors { left: parent.left; leftMargin: 18; verticalCenter: parent.verticalCenter }
            Label { text: String(parent.parent.value); style: Theme.headlineMedium; color: Theme.accent }
            Label { text: parent.parent.label; style: Theme.labelMedium; color: Theme.textDim }
        }
    }
}
