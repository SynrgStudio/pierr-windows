import QtQuick
import Pierr

// Settings: the Stremio account, addons, playback, downloads, metadata, language, backup, updates.
// Account and addons on the left, the rest on the right when the window is wide enough.
Item {
    id: screen
    property string mediaType
    property int tmdbId
    property bool autoplay
    property int season: -1

    readonly property var s: App.settings.values
    readonly property bool twoColumns: width >= 1120

    SettingsModel {
        id: sm
        onMessage: text => Nav.toast(text)
        onSignedIn: password.text = ""
        onAddonAdded: addonUrl.text = ""
    }

    function set(name, value) { App.settings.set(name, value) }
    /** For --tour. */
    function scrollTo(y) { page.scrollTo(y, false) }

    ScrollPage {
        id: page
        anchors.fill: parent
        bottomPadding: 28

        Label { x: Theme.gutter; topPadding: 28; bottomPadding: 8; text: S.t("settings_title"); style: Theme.headlineMedium }

        Flow {
            id: columns
            x: Theme.gutter
            width: screen.twoColumns ? Math.min(1600, screen.width - 2 * Theme.gutter) : Math.min(860, screen.width - 2 * Theme.gutter)
            spacing: 20
            readonly property real columnWidth: screen.twoColumns ? (width - 20) / 2 : width

            Column {
                width: columns.columnWidth
                spacing: 18
                // --- Stremio account ---------------------------------------------------------
                Section {
                    title: S.t("settings_stremio_title")
                    subtitle: S.t("settings_stremio_subtitle")
                    Column {
                        width: parent.width
                        spacing: 12
                        visible: !!screen.s.stremioAuthKey
                        Row {
                            spacing: 8
                            Rectangle { width: 10; height: 10; radius: 5; color: Theme.good; anchors.verticalCenter: parent.verticalCenter }
                            Label { text: screen.s.stremioEmail || ""; style: Theme.bodyMedium }
                        }
                        Row {
                            spacing: 8
                            PillButton { text: S.t(sm.busy ? "settings_syncing" : "settings_sync"); icon: "refresh"; primary: true; enabled: !sm.busy; onClicked: sm.sync() }
                            PillButton { text: S.t("settings_sign_out"); onClicked: sm.signOut() }
                        }
                        // "Download on…": how this computer shows up on the account's other devices.
                        Toggle {
                            title: S.t("settings_receive_downloads")
                            hint: S.t("settings_receive_downloads_hint")
                            checked: screen.s.receiveDownloads
                            onToggled: on => { screen.set("receiveDownloads", on); App.devices.announce() }
                        }
                        Column {
                            visible: screen.s.receiveDownloads
                            width: parent.width
                            spacing: 4
                            FieldLabel { text: S.t("settings_device_name") }
                            TextBox {
                                id: deviceName
                                width: parent.width
                                placeholder: App.devices.defaultName
                                text: screen.s.deviceName
                            }
                            Connections {
                                target: deviceName.input
                                function onTextEdited() {
                                    screen.set("deviceName", deviceName.text.trim())
                                    App.devices.announce()
                                }
                            }
                        }
                    }
                    Column {
                        width: parent.width
                        spacing: 8
                        visible: !screen.s.stremioAuthKey
                        TextBox { id: email; width: parent.width; placeholder: S.t("settings_email") }
                        TextBox { id: password; width: parent.width; placeholder: S.t("settings_password"); password: true; onAccepted: signIn.clicked() }
                        PillButton {
                            id: signIn
                            text: S.t(sm.busy ? "settings_signing_in" : "settings_sign_in")
                            primary: true
                            enabled: !sm.busy && email.text.trim() !== "" && password.text !== ""
                            onClicked: if (enabled) sm.signIn(email.text, password.text)
                        }
                        Label { width: parent.width; text: S.t("settings_password_note"); style: Theme.bodySmall; color: Theme.textFaint; wrapMode: Text.WordWrap }
                    }
                }
                // --- Addons ------------------------------------------------------------------
                Section {
                    title: S.t("settings_addons_title")
                    subtitle: S.t("settings_addons_subtitle")
                    Repeater {
                        model: screen.s.addons
                        delegate: Item {
                            required property var modelData
                            width: parent.width
                            height: 52
                            RoundImage {
                                id: logo
                                width: 38; height: 38; radius: 10
                                anchors.verticalCenter: parent.verticalCenter
                                source: modelData.logo || ""
                                fillMode: Image.PreserveAspectFit
                            }
                            Column {
                                anchors { left: logo.right; leftMargin: 12; right: controls.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                                Label { width: parent.width; text: modelData.name; style: Theme.bodyMedium }
                                Label { width: parent.width; text: modelData.resources.map(r => r.name).join(" · "); style: Theme.bodySmall; color: Theme.textFaint }
                            }
                            Row {
                                id: controls
                                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                                spacing: 10
                                Toggle { width: 46; anchors.verticalCenter: parent.verticalCenter; checked: modelData.enabled; onToggled: on => sm.setAddonEnabled(modelData.transportUrl, on) }
                                PillButton { text: S.t("common_remove"); onClicked: sm.removeAddon(modelData.transportUrl) }
                            }
                        }
                    }
                    Label { visible: screen.s.addons.length === 0; text: S.t("settings_addons_empty"); style: Theme.bodySmall; color: Theme.textDim }
                    Item { width: 1; height: 6 }
                    Row {
                        width: parent.width
                        spacing: 10
                        TextBox { id: addonUrl; width: parent.width - addAddon.width - 10; placeholder: S.t("settings_addon_url"); onAccepted: sm.addAddon(text) }
                        PillButton { id: addAddon; anchors.verticalCenter: parent.verticalCenter; text: S.t(sm.addingAddon ? "settings_adding_addon" : "settings_add_addon"); icon: "add"; onClicked: sm.addAddon(addonUrl.text) }
                    }
                }
            }

            Column {
                width: columns.columnWidth
                spacing: 18
                // --- Playback ------------------------------------------------------------------
                Section {
                    title: S.t("settings_playback_title")
                    FieldLabel { text: S.t("settings_preferred_audio") }
                    Choice {
                        options: [["", S.t("settings_lang_original")], ["es", S.t("settings_lang_spanish")], ["en", S.t("settings_lang_english")], ["pt", S.t("settings_lang_portuguese")], ["ja", S.t("settings_lang_japanese")]]
                        selected: screen.s.audioLanguage
                        onPicked: v => screen.set("audioLanguage", v)
                    }
                    FieldLabel { text: S.t("settings_subtitles") }
                    Choice {
                        options: [["", S.t("settings_lang_off")], ["es", S.t("settings_lang_spanish")], ["en", S.t("settings_lang_english")], ["pt", S.t("settings_lang_portuguese")]]
                        selected: screen.s.subtitleLanguage
                        onPicked: v => screen.set("subtitleLanguage", v)
                    }
                    FieldLabel { text: S.t("settings_subtitle_size") }
                    Choice {
                        options: [[0.85, S.t("settings_size_small")], [1.0, S.t("settings_size_normal")], [1.2, S.t("settings_size_large")], [1.45, S.t("settings_size_huge")]]
                        selected: Math.round(screen.s.subtitleScale * 100) / 100
                        onPicked: v => screen.set("subtitleScale", v)
                    }
                    FieldLabel { text: S.t("settings_subtitle_style") }
                    // How they will look.
                    Rectangle {
                        width: parent.width
                        height: 130
                        radius: 12
                        gradient: Gradient {
                            GradientStop { position: 0; color: "#3A4A5E" }
                            GradientStop { position: 0.5; color: "#1B2430" }
                            GradientStop { position: 1; color: "#0B0F14" }
                        }
                        Rectangle {
                            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: screen.s.subtitlePosition === "low" ? 6 : screen.s.subtitlePosition === "high" ? 34 : 16 }
                            width: sample.implicitWidth + 12
                            height: sample.implicitHeight + 4
                            color: screen.s.subtitleEdge === "box" ? "#B3000000" : "transparent"
                            Text {
                                id: sample
                                anchors.centerIn: parent
                                text: S.t("settings_subtitle_sample")
                                color: screen.s.subtitleColor === "yellow" ? "#FFE45C" : screen.s.subtitleColor === "cyan" ? "#7DE3FF" : "white"
                                font.pixelSize: 20 * screen.s.subtitleScale
                                font.family: screen.s.subtitleFont === "serif" ? "Georgia" : "Segoe UI"
                                font.weight: screen.s.subtitleFont === "bold" ? Font.Bold : Font.Medium
                                style: screen.s.subtitleEdge === "outline" ? Text.Outline : screen.s.subtitleEdge === "shadow" ? Text.Raised : Text.Normal
                                styleColor: "black"
                            }
                        }
                    }
                    Item { width: 1; height: 4 }
                    Grid {
                        id: styles
                        width: parent.width
                        columns: 2
                        columnSpacing: 28
                        rowSpacing: 6
                        Column {
                            width: (styles.width - 28) / 2
                            FieldLabel { text: S.t("settings_subtitle_color") }
                            Choice { options: [["white", S.t("settings_color_white")], ["yellow", S.t("settings_color_yellow")], ["cyan", S.t("settings_color_cyan")]]; selected: screen.s.subtitleColor; onPicked: v => screen.set("subtitleColor", v) }
                        }
                        Column {
                            width: (styles.width - 28) / 2
                            FieldLabel { text: S.t("settings_subtitle_font") }
                            Choice { options: [["medium", S.t("settings_font_medium")], ["bold", S.t("settings_font_bold")], ["serif", S.t("settings_font_serif")]]; selected: screen.s.subtitleFont; onPicked: v => screen.set("subtitleFont", v) }
                        }
                        Column {
                            width: (styles.width - 28) / 2
                            FieldLabel { text: S.t("settings_subtitle_edge") }
                            Choice { options: [["outline", S.t("settings_edge_outline")], ["shadow", S.t("settings_edge_shadow")], ["box", S.t("settings_edge_box")]]; selected: screen.s.subtitleEdge; onPicked: v => screen.set("subtitleEdge", v) }
                        }
                        Column {
                            width: (styles.width - 28) / 2
                            FieldLabel { text: S.t("settings_subtitle_position") }
                            Choice { options: [["low", S.t("settings_position_low")], ["normal", S.t("settings_position_normal")], ["high", S.t("settings_position_high")]]; selected: screen.s.subtitlePosition; onPicked: v => screen.set("subtitlePosition", v) }
                        }
                    }
                    Item { width: 1; height: 6 }
                    Toggle { title: S.t("settings_autoplay_next"); checked: screen.s.autoplayNext; onToggled: on => screen.set("autoplayNext", on) }
                    Toggle { title: S.t("settings_auto_play"); hint: S.t("settings_auto_play_hint"); checked: screen.s.autoPlayBest; onToggled: on => screen.set("autoPlayBest", on) }
                    FieldLabel { text: S.t("settings_auto_quality") }
                    Choice { options: [["4K", "4K"], ["1080p", "1080p"], ["720p", "720p"]]; selected: screen.s.autoMaxQuality; onPicked: v => screen.set("autoMaxQuality", v) }
                    FieldLabel { text: S.t("settings_auto_size") }
                    Choice { options: [[0, S.t("settings_size_any")], [2, "2 GB"], [5, "5 GB"], [10, "10 GB"]]; selected: screen.s.autoMaxSizeGb; onPicked: v => screen.set("autoMaxSizeGb", v) }
                }
                // --- Notifications and the notification area ---------------------------------
                Section {
                    title: S.t("settings_alerts_title")
                    subtitle: S.t("settings_alerts_subtitle")
                    Toggle { title: S.t("settings_alerts_toggle"); checked: screen.s.episodeAlerts; onToggled: on => screen.set("episodeAlerts", on) }
                    Toggle { title: S.t("reader_alerts_toggle"); checked: screen.s.chapterAlerts; onToggled: on => screen.set("chapterAlerts", on) }
                    Toggle {
                        visible: !!screen.s.stremioAuthKey
                        title: S.t("settings_handoff_toggle")
                        hint: S.t("settings_handoff_note")
                        checked: screen.s.handoffAlerts
                        onToggled: on => screen.set("handoffAlerts", on)
                    }
                    Toggle { title: S.t("settings_close_to_tray"); hint: S.t("settings_close_to_tray_hint"); checked: screen.s.closeToTray; onToggled: on => screen.set("closeToTray", on) }
                    Toggle { title: S.t("settings_start_with_windows"); hint: S.t("settings_start_with_windows_hint"); checked: screen.s.startWithWindows; onToggled: on => screen.set("startWithWindows", on) }
                }
                // --- AniList (reading progress) -----------------------------------------------
                Section {
                    title: S.t("tracking_settings_title")
                    subtitle: S.t("tracking_settings_subtitle")
                    Label {
                        visible: !App.tracking.configured
                        width: parent.width
                        text: S.t("tracking_unavailable")
                        style: Theme.bodyMedium
                        color: Theme.textDim
                        wrapMode: Text.WordWrap
                    }
                    Row {
                        visible: App.tracking.connected
                        spacing: 12
                        Label { anchors.verticalCenter: parent.verticalCenter; text: S.t("tracking_connected_as", [App.tracking.user]); style: Theme.titleSmall }
                        PillButton { text: S.t("tracking_disconnect"); onClicked: App.tracking.signOut() }
                    }
                    Column {
                        visible: App.tracking.configured && !App.tracking.connected
                        width: parent.width
                        spacing: 10
                        PillButton { text: S.t("tracking_connect"); icon: "link"; primary: true; onClicked: App.tracking.openSignIn() }
                        Label { width: parent.width; text: S.t("tracking_paste_hint"); style: Theme.bodySmall; color: Theme.textFaint; wrapMode: Text.WordWrap }
                        Row {
                            width: parent.width
                            spacing: 8
                            TextBox { id: anilistToken; width: parent.width - saveToken.width - 8; placeholder: S.t("tracking_token"); password: true }
                            PillButton { id: saveToken; text: S.t("reader_save"); icon: "check"; onClicked: App.tracking.signIn(anilistToken.text) }
                        }
                        Connections {
                            target: App.tracking
                            function onSignInFailed() { Nav.toast(S.t("tracking_failed")) }
                            function onSignedIn() { anilistToken.text = "" }
                        }
                    }
                }
                // --- Downloads ----------------------------------------------------------------
                Section {
                    title: S.t("settings_downloads_title")
                    subtitle: S.t("desktop_downloads_subtitle")
                    Toggle { title: S.t("settings_smart_downloads"); hint: S.t("settings_smart_downloads_hint"); checked: screen.s.smartDownloads; onToggled: on => screen.set("smartDownloads", on) }
                    FieldLabel { text: S.t("desktop_download_folder") }
                    Row {
                        width: parent.width
                        spacing: 8
                        Label {
                            width: parent.width - change.width - (reset.visible ? reset.width + 8 : 0) - 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: screen.s.downloadFolder || sm.defaultDownloads
                            style: Theme.bodyMedium
                            color: Theme.textDim
                            elide: Text.ElideMiddle
                        }
                        PillButton { id: change; text: S.t("desktop_change_folder"); onClicked: sm.chooseDownloadFolder() }
                        PillButton { id: reset; visible: !!screen.s.downloadFolder; text: S.t("desktop_default_folder"); onClicked: sm.setDownloadFolder("") }
                    }
                }
                // --- Metadata -----------------------------------------------------------------
                Section {
                    title: S.t("settings_metadata_title")
                    subtitle: S.t("settings_metadata_subtitle")
                    FieldLabel { text: S.t("settings_language") }
                    Choice {
                        options: [["es-MX", S.t("settings_lang_spanish_latam")], ["es-ES", S.t("settings_lang_spanish_spain")], ["pt-BR", S.t("settings_lang_portuguese")], ["en-US", S.t("settings_lang_english")]]
                        selected: screen.s.language
                        onPicked: v => {
                            screen.set("language", v)
                            HomeModel.reload()
                        }
                    }
                    Item { width: 1; height: 8 }
                    TextBox { id: tmdbKey; width: parent.width; placeholder: S.t("settings_tmdb_key"); password: true; text: screen.s.tmdbKey }
                    PillButton {
                        text: S.t("settings_save_key")
                        icon: "check"
                        onClicked: {
                            sm.saveTmdbKey(tmdbKey.text)
                            HomeModel.reload()
                        }
                    }
                }
                // --- App language -------------------------------------------------------------
                Section {
                    title: S.t("desktop_app_language")
                    subtitle: S.t("desktop_app_language_hint")
                    Choice {
                        options: [["", S.t("desktop_lang_system")], ["en", "English"], ["es", "Español"], ["pt", "Português"]]
                        selected: screen.s.appLanguage
                        onPicked: v => screen.set("appLanguage", v)
                    }
                }
                // --- Backup -------------------------------------------------------------------
                Section {
                    title: S.t("settings_backup_title")
                    subtitle: S.t("desktop_backup_subtitle")
                    Row {
                        spacing: 8
                        PillButton { text: S.t("settings_backup_export"); icon: "download"; onClicked: sm.chooseExportFile() }
                        PillButton { text: S.t("settings_backup_import"); icon: "refresh"; onClicked: sm.chooseImportFile() }
                    }
                }
                // --- Updates ------------------------------------------------------------------
                Section {
                    title: S.t("settings_updates_title")
                    subtitle: S.t("desktop_updates_subtitle", [App.version])
                    Toggle { title: S.t("settings_updates_toggle"); checked: screen.s.checkUpdates; onToggled: on => screen.set("checkUpdates", on) }
                    Item { width: 1; height: 6 }
                    PillButton {
                        id: checkButton
                        property bool checking: false
                        visible: Updater.state === "idle"
                        text: S.t(checking ? "settings_checking" : "settings_check_now")
                        icon: "refresh"
                        onClicked: if (!checking) { checking = true; Updater.checkNow() }
                        Connections {
                            target: Updater
                            function onChecked(found) { checkButton.checking = false; if (!found) Nav.toast(S.t("settings_up_to_date")) }
                            function onCheckFailed() { checkButton.checking = false; Nav.toast(S.t("settings_check_failed")) }
                        }
                    }
                    UpdateCard { visible: Updater.state !== "idle"; width: parent.width }
                }
            }
        }
        Label { x: Theme.gutter; topPadding: 24; text: "Pierr " + App.version; style: Theme.bodySmall; color: Theme.textFaint }
    }

    component Section: Rectangle {
        id: section
        property string title
        property string subtitle
        default property alias content: body.data
        width: parent ? parent.width : 400
        height: inner.implicitHeight + 40
        radius: 18
        color: Theme.surface
        border.color: Theme.outline
        // Sections are spaced by their own top margin, like the Compose version.
        Column {
            id: inner
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
            spacing: 4
            Label { width: parent.width; text: section.title; style: Theme.titleLarge }
            Label { width: parent.width; visible: section.subtitle !== ""; text: section.subtitle; style: Theme.bodySmall; color: Theme.textDim; wrapMode: Text.WordWrap }
            Item { width: 1; height: 10 }
            Column { id: body; width: parent.width; spacing: 8 }
        }
    }
    component FieldLabel: Label {
        style: Theme.labelLarge
        color: Theme.textDim
        topPadding: 6
    }
    component Choice: Flow {
        id: choice
        property var options: []
        property var selected
        signal picked(var value)
        width: parent ? parent.width : 300
        spacing: 8
        Repeater {
            model: choice.options
            delegate: Chip {
                required property var modelData
                text: modelData[1]
                active: modelData[0] === choice.selected
                onClicked: choice.picked(modelData[0])
            }
        }
    }
}
