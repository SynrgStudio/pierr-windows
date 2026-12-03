import QtQuick
import Pierr

// The panels on the right of the video: audio and subtitles, sound, sleep timer, TVs.
Item {
    id: panels
    property string panel: ""
    property var controller
    signal done()

    readonly property var status: controller.status
    readonly property var playback: controller.playback
    width: panel === "tracks" ? 420 : 380
    visible: panel !== ""

    Rectangle {
        anchors.fill: parent
        radius: 18
        color: "#F0101318"
        // Takes the click, so what is behind doesn't get it too.
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds }
    }

    ScrollPage {
        anchors { fill: parent; margins: 18 }
        bottomPadding: 0
        column.spacing: 6

        // --- Audio and subtitles ------------------------------------------------------------
        Column {
            visible: panels.panel === "tracks"
            width: parent.width
            spacing: 4
            onVisibleChanged: if (visible) panels.controller.loadExternalSubtitles()

            Heading { text: S.t("tracks_audio") }
            Label {
                visible: audio.count === 0
                text: S.t("tracks_audio_not_loaded")
                style: Theme.bodySmall
                color: Theme.textDim
            }
            Repeater {
                id: audio
                model: panels.status.tracks.filter(t => t.type === "audio")
                delegate: Option {
                    required property var modelData
                    label: panels.controller.trackLabel(modelData)
                    detail: modelData.codec || ""
                    selected: modelData.selected
                    onClicked: panels.controller.selectAudio(modelData.id)
                }
            }
            Gap {}
            Heading { text: S.t("tracks_subtitles") }
            Option {
                label: S.t("subs_off")
                selected: !panels.status.tracks.some(t => t.type === "sub" && t.selected) && !panels.status.externalOn
                onClicked: panels.controller.subtitlesOff()
            }
            Repeater {
                model: panels.status.tracks.filter(t => t.type === "sub" && !t.external)
                delegate: Option {
                    required property var modelData
                    label: panels.controller.trackLabel(modelData)
                    selected: modelData.selected && !panels.status.externalOn
                    onClicked: panels.controller.selectEmbeddedSubtitle(modelData.id)
                }
            }
            Label { leftPadding: 12; topPadding: 8; text: S.t("subs_online"); style: Theme.labelLarge; color: Theme.textDim }
            Spinner {
                visible: !panels.status.externalSubs || panels.status.loadingSubs
                running: visible
                width: 20; height: 20
                x: 12
            }
            Label {
                visible: !!panels.status.externalSubs && panels.status.externalSubs.length === 0 && !panels.status.loadingSubs
                leftPadding: 12
                text: S.t("subs_none_online")
                style: Theme.bodySmall
                color: Theme.textDim
            }
            Repeater {
                // Several files in one language: numbered, so they can be told apart.
                model: {
                    const subs = (panels.status.externalSubs || []).slice(0, 40)
                    const totals = {}
                    subs.forEach(s => { const n = panels.controller.languageLabel(s.lang); totals[n] = (totals[n] || 0) + 1 })
                    const seen = {}
                    return subs.map(s => {
                        const name = panels.controller.languageLabel(s.lang)
                        seen[name] = (seen[name] || 0) + 1
                        return { sub: s, label: totals[name] > 1 ? name + " " + seen[name] : name }
                    })
                }
                delegate: Option {
                    required property var modelData
                    label: modelData.label
                    detail: (modelData.sub.id || "").startsWith("local") ? S.t("subs_saved") : ""
                    selected: !!panels.status.externalOn && panels.status.externalOn.url === modelData.sub.url
                    onClicked: panels.controller.selectExternalSubtitle(modelData.sub)
                }
            }
            Gap {}
            Heading { text: S.t("subs_sync") }
            Label { width: parent.width; text: S.t("subs_sync_hint"); style: Theme.bodySmall; color: Theme.textDim; wrapMode: Text.WordWrap }
            Row {
                spacing: 8
                topPadding: 6
                readonly property real delay: panels.status.subtitleDelayMs
                SmallButton { text: "−0.5 s"; onClicked: panels.controller.setSubtitleDelay(parent.delay - 500) }
                SmallButton { text: "−0.1 s"; onClicked: panels.controller.setSubtitleDelay(parent.delay - 100) }
                Label {
                    width: Math.max(70, implicitWidth)
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignHCenter
                    text: parent.delay === 0 ? S.t("subs_no_offset") : (parent.delay > 0 ? "+" : "") + (parent.delay / 1000).toFixed(1) + " s"
                    style: Theme.labelLarge
                }
                SmallButton { text: "+0.1 s"; onClicked: panels.controller.setSubtitleDelay(parent.delay + 100) }
                SmallButton { text: "+0.5 s"; onClicked: panels.controller.setSubtitleDelay(parent.delay + 500) }
            }
            SmallButton { visible: panels.status.subtitleDelayMs !== 0; text: S.t("subs_reset"); onClicked: panels.controller.setSubtitleDelay(0) }
            Gap {}
            Heading { text: S.t("subs_second") }
            Label { width: parent.width; text: S.t("subs_second_hint"); style: Theme.bodySmall; color: Theme.textDim; wrapMode: Text.WordWrap }
            Option { label: S.t("subs_off"); selected: !panels.status.second; onClicked: panels.controller.selectSecondSubtitle(null) }
            Repeater {
                model: {
                    const seen = {}
                    return (panels.status.externalSubs || []).filter(s => {
                        const k = panels.controller.languageLabel(s.lang)
                        if (seen[k]) return false
                        seen[k] = true
                        return true
                    }).slice(0, 12)
                }
                delegate: Option {
                    required property var modelData
                    label: panels.controller.languageLabel(modelData.lang)
                    selected: !!panels.status.second && panels.status.second.url === modelData.url
                    onClicked: panels.controller.selectSecondSubtitle(modelData)
                }
            }
            Gap {}
            Heading { text: S.t("tracks_speed") }
            Flow {
                width: parent.width
                spacing: 6
                Repeater {
                    model: [0.75, 1.0, 1.25, 1.5, 2.0]
                    delegate: Chip {
                        required property real modelData
                        text: modelData === 1.0 ? S.t("tracks_speed_normal") : modelData + "x"
                        active: Math.abs(panels.playback.speed - modelData) < 0.01
                        onClicked: panels.controller.setSpeed(modelData)
                    }
                }
            }
        }

        // --- Sound ------------------------------------------------------------------------------
        Column {
            visible: panels.panel === "sound"
            width: parent.width
            spacing: 6
            readonly property var settings: App.settings.values
            Heading { text: S.t("sound_title") }
            Toggle { title: S.t("sound_night"); hint: S.t("sound_night_hint"); checked: parent.settings.nightMode; onToggled: on => panels.controller.setSound("nightMode", on) }
            Toggle { title: S.t("sound_dialogue"); hint: S.t("sound_dialogue_hint"); checked: parent.settings.dialogueBoost; onToggled: on => panels.controller.setSound("dialogueBoost", on) }
            Gap {}
            Label { text: S.t("sound_boost"); style: Theme.bodyLarge }
            Label { width: parent.width; text: S.t("desktop_sound_boost_hint"); style: Theme.bodySmall; color: Theme.textDim; wrapMode: Text.WordWrap }
            Row {
                spacing: 6
                topPadding: 6
                Repeater {
                    model: [100, 150, 200]
                    delegate: Chip {
                        required property int modelData
                        text: modelData === 100 ? S.t("sound_boost_off") : modelData + "%"
                        active: App.settings.values.volumeBoost === modelData
                        onClicked: panels.controller.setSound("volumeBoost", modelData)
                    }
                }
            }
        }

        // --- Sleep timer ------------------------------------------------------------------------
        Column {
            visible: panels.panel === "sleep"
            width: parent.width
            spacing: 4
            readonly property var sleep: panels.status.sleep
            Heading { text: S.t("sleep_timer") }
            Label { width: parent.width; text: S.t("desktop_sleep_hint"); style: Theme.bodySmall; color: Theme.textDim; wrapMode: Text.WordWrap; bottomPadding: 6 }
            Option { label: S.t("sleep_off"); selected: !parent.sleep; onClicked: { panels.controller.setSleepTimer(0); panels.done() } }
            Repeater {
                model: [15, 30, 45]
                delegate: Option {
                    required property int modelData
                    label: S.p("sleep_minutes", modelData, [modelData])
                    selected: !!panels.status.sleep && panels.status.sleep.minutes === modelData
                    onClicked: { panels.controller.setSleepTimer(modelData); panels.done() }
                }
            }
            Option { label: S.t("sleep_one_hour"); selected: !!parent.sleep && parent.sleep.minutes === 60; onClicked: { panels.controller.setSleepTimer(60); panels.done() } }
            Option { label: S.t("sleep_hour_and_minutes", [30]); selected: !!parent.sleep && parent.sleep.minutes === 90; onClicked: { panels.controller.setSleepTimer(90); panels.done() } }
            Option {
                label: S.t(panels.status.request && panels.status.request.type === "Tv" ? "sleep_end_of_episode" : "sleep_end_of_movie")
                selected: !!parent.sleep && parent.sleep.endOfVideo
                onClicked: { panels.controller.setSleepTimer(-1); panels.done() }
            }
            Label {
                visible: !!parent.sleep
                topPadding: 8
                text: !parent.sleep ? "" : parent.sleep.endOfVideo ? S.t("sleep_pausing_at_end") : S.t("sleep_pausing_in_minutes", [parent.sleep.minutesLeft])
                style: Theme.labelLarge
                color: Theme.accent
            }
        }

        // --- TVs ------------------------------------------------------------------------------
        Column {
            visible: panels.panel === "cast"
            width: parent.width
            spacing: 6
            // Measuring stays off the network (no firewall questions on a hidden desktop).
            onVisibleChanged: if (!benchMode) visible ? panels.controller.openCastPicker() : panels.controller.closeCastPicker()
            readonly property var cast: panels.controller.cast

            Heading { text: S.t("cast_title") }
            Row {
                visible: parent.cast.searching || parent.cast.devices.length === 0
                width: parent.width
                spacing: 8
                bottomPadding: 8
                Spinner { id: castSpinner; visible: parent.parent.cast.searching; running: visible; width: 16; height: 16; anchors.verticalCenter: parent.verticalCenter }
                Label {
                    width: parent.width - (castSpinner.visible ? 24 : 0)
                    text: S.t(parent.parent.cast.searching ? "desktop_cast_searching" : "desktop_cast_none")
                    style: Theme.bodySmall
                    color: Theme.textDim
                    wrapMode: Text.WordWrap
                }
            }
            Repeater {
                model: parent.cast.devices
                delegate: Option {
                    required property var modelData
                    label: modelData.name
                    detail: S.t("cast_kind_tv")
                    onClicked: { panels.controller.castTo(modelData.udn); panels.done() }
                }
            }
        }
    }

    component Heading: Label {
        style: Theme.titleMedium
        bottomPadding: 6
    }
    component Gap: Item { width: 1; height: 14 }
    component SmallButton: Rectangle {
        id: small
        property alias text: smallLabel.text
        signal clicked()
        width: smallLabel.implicitWidth + 20
        height: 30
        radius: 10
        color: smallHover.hovered ? "#33FFFFFF" : "#1FFFFFFF"
        Label { id: smallLabel; anchors.centerIn: parent; style: Theme.labelMedium }
        HoverHandler { id: smallHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: small.clicked() }
    }
    component Option: Rectangle {
        id: option
        property string label
        property string detail
        property bool selected: false
        signal clicked()
        width: parent ? parent.width : 300
        height: optionText.implicitHeight + 18
        radius: 10
        color: selected ? "#337DD3FC" : (optionHover.hovered ? "#14FFFFFF" : "transparent")
        Column {
            id: optionText
            anchors { left: parent.left; leftMargin: 12; right: check.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            Label { width: parent.width; text: option.label; style: Theme.bodyMedium; color: option.selected ? Theme.accent : Theme.text }
            Label { width: parent.width; visible: option.detail !== ""; text: option.detail; style: Theme.bodySmall; color: Theme.textFaint }
        }
        Icon { id: check; visible: option.selected; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } name: "check"; size: 18; color: Theme.accent }
        HoverHandler { id: optionHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: option.clicked() }
    }
}
