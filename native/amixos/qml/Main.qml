// A mix OS main window: header, page rail, the current page. Pages come from engine.pages (the same groups and names as the web console had).
import QtQuick
import AmixOS   // this module: brings the Theme singleton (a plain directory import would see Theme as an ordinary type)
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window

ApplicationWindow {
    id: root
    // shown by main.cpp once it is built and placed (centred on the work area of its screen, or where it was last, kept on a
    // connected screen): it never shows an empty white frame first, nor opens wherever Windows cascades a new window
    visible: false
    // the designed size, never more than the screen's work area (a 1366 x 768 laptop): the window never sizes itself from a page's
    // content, and its minimum stays inside the screen as well
    readonly property bool realScreen: Qt.platform.pluginName !== "offscreen" && Screen.desktopAvailableWidth > 0 && Screen.desktopAvailableHeight > 0   // the checks draw offscreen at the designed size
    width: 1380
    height: 860
    minimumWidth: 720
    minimumHeight: 480
    // set ONCE, when the window is made (a binding to the screen would resize the window by itself later, which is the bug this stops)
    function fitScreen() { if (!realScreen) return; const aw = Screen.desktopAvailableWidth, ah = Screen.desktopAvailableHeight
        minimumWidth = Math.min(720, aw); minimumHeight = Math.min(480, ah); width = Math.min(width, aw); height = Math.min(height, ah) }
    title: Theme.product + " " + appVersion + " · " + Theme.vendor + " · build " + buildStamp
    property bool forceSetup: false   // the smoke / shots show the wizard on demand
    // THE FACTORY SETUP LOCKS THE CONSOLE: while it is up, nothing under it takes a click, a wheel or a keyboard shortcut
    readonly property bool setupLocked: forceSetup || !settings.setupDone
    color: Theme.obsidian
    // FIT THE SCREEN (main.cpp): when the window as designed does not fit the work area (a small laptop, or an enlarged interface), or
    // in RESPONSIVE zoom, it opens maximised instead of hanging over the edges
    // the page shown. Read from the START PAGE setting ONCE: a binding to it ran again on every settings change (the settings object has
    // one change signal), so a setting saved before the first click (the audio starting, a device remembered) sent the window back to
    // the start page and logged a binding loop on "current"
    property string current: ""
    property int pageStatus: Loader.Null   // the shown page's Loader status (set by the page cache)
    readonly property bool pageReady: current === "mixer" ? mixerKeep.status === Loader.Ready : pageStatus === Loader.Ready   // the bench times a page switch up to the frame after this
    property bool mixerEver: false   // the mixer has been opened once: from then on it stays built
    // LOW-CPU INTERFACE: the meters redraw at 30 fps in front, 4 fps behind another app, 1 fps minimised (the sound is never throttled).
    // Not on the offscreen platform (--smoke, --shots, --film): there the window is never "active" and the film needs every frame.
    function uiActivity() { if (Qt.platform.pluginName === "offscreen") return; engine.setUiActivity(visibility === Window.Minimized || visibility === Window.Hidden || !visible ? 0 : active ? 2 : 1) }
    onActiveChanged: uiActivity()
    onVisibilityChanged: uiActivity()
    Component.onCompleted: { fitScreen(); if (current === "") current = settings.startPage; touchPage(current); if (current === "mixer") mixerEver = true; if (settings.journalNote !== "") Qt.callLater(function () { say(i18n.t(settings.journalNote, i18n.lang)); settings.clearJournalNote() }) }
    // MEMORY: a closed page's items are freed, but its JavaScript objects wait for the QML garbage collector, which runs only under
    // allocation pressure, so every page visit used to add ~5 MB that stayed. Collected once the user has settled on a page.
    Timer { id: gcTimer; interval: 1200; onTriggered: gc() }
    // WARM-UP: a few seconds after start, every page's QML is compiled in the background (nothing is created, so no page starts a scan
    // or a service): the first click on any page then costs only building it, not compiling it too.
    property var warmQueue: ["AccessPage", "AccountPage", "AcousticsPage", "AdminPage", "AiMixPage", "ArrangePage", "BluetoothPage", "CalibratePage", "CascadePage", "CloudPage",
        "CompressorPage", "ConnectionsPage", "DelayPage", "DiagnosticsPage", "EffectsPage", "EngineControlPage", "FramePage", "GatePage", "GroupFadersPage", "AssignPage", "HelpPage",
        "LevelsPage", "LicensePage", "LiveSourcesPage", "LoudnessPage", "MasteringPage", "MediaPage", "MicEqPage", "MixerPage", "NetworkPage", "PhasePage", "PluginsPage",
        "PresetsPage", "RoutingPage", "PlugsPage", "RtaEqPage", "SamplesPage", "ScenesPage", "ScorePage", "AmpPage", "AssistantPage", "StorePage", "SendToPage", "SettingsPage", "SoundCardPage", "SpatialPage", "CinemaPage", "TonePage", "ToolsPage", "WaveformPage"]
    property var warmKeep: []
    Timer { id: warmTimer; interval: 60; repeat: true; running: false
        onTriggered: { if (!root.warmQueue.length) { stop(); return }
            const n = root.warmQueue.shift(); const c = Qt.createComponent("qrc:/qt/qml/AmixOS/qml/" + n + ".qml", Component.Asynchronous); root.warmKeep.push(c) } }
    Timer { interval: 3000; running: asyncPages; onTriggered: { warmTimer.start(); if (pageCacheOff) return; root.mixerEver = true; root.touchPage("asio", true); if (!graphics.saver) preTimer.start() } }   // the most used pages (MIXER, SOUND CARD) built ahead, in the background
    // IDLE PRE-BUILD: the next most used pages, one at a time while nothing else is being built, hidden in the page cache (oldest first to
    // go, so memory stays within the cache's 6 pages): the first click on them is a frame. Not with Windows battery saver on.
    property var preQueue: ["home", "dsp", "routing", "meter"]
    Timer { id: preTimer; interval: 450; repeat: true
        onTriggered: { if (graphics.saver || !root.preQueue.length || root.pageUsed.length >= root.pageCacheMax - 1) { stop(); return }
            if (root.pageStatus === Loader.Loading || mixerKeep.status === Loader.Loading || engine.busy) return
            const id = root.preQueue.shift(); if (id !== root.current && root.pageSlots.indexOf(id) < 0) root.touchPage(id, true) } }
    LayoutMirroring.enabled: i18n.rtl
    Binding { target: Theme; property: "dark"; value: settings.darkTheme }
    Binding { target: Theme; property: "scheme"; value: settings.colorTheme }
    Binding { target: Theme; property: "fluid"; value: !graphics.lowPower }    // BATTERY: solid panels, no sheen
    Binding { target: Theme; property: "motion"; value: !graphics.lowPower }
    // THE SECTION COLOUR: the open page's group (MIX, ROUTE, METER ...) tints the aurora, the header line and the rail
    Binding { target: Theme; property: "accent"; value: { const p = root.pageById[root.current]; return p ? Theme.groupColor(p.group) : Theme.orange } }
    Aurora { anchors.fill: parent; z: -1; visible: Theme.glass; motion: Theme.glass && settings.colorMotion && graphics.heavyEffects; accent: Theme.accent }
    LayoutMirroring.childrenInherit: true
    // SOFT RESTART: the console starts over without closing: engine off, sound cards scanned again, the remembered device (or the best one) started, the page rebuilt, the boot screen shown
    property bool autoFailed: false
    readonly property bool testRun: Qt.application.arguments.indexOf("--smoke") >= 0 || Qt.application.arguments.indexOf("--shots") >= 0 || Qt.application.arguments.indexOf("--bench") >= 0   // the checks drive the engine themselves
    function autoAudio() { if (root.testRun || engine.running || engine.busy) return; root.autoFailed = !settings.startLastDevice() }   // the remembered card, else AUTO DETECT (default output + the default microphone)
    // PAGE CACHE: the last few pages opened stay built (hidden, their timers and meters stop with their visibility), so going back
    // to one is a frame, not a rebuild. Capped: the oldest page is let go when a new one comes in (memory stays bounded).
    readonly property int pageCacheMax: pageCacheOff ? 1 : 6   // AMIX_PAGE_CACHE=0: every page rebuilt on each visit (as before; for the bench)
    property var pageSlots: ["", "", "", "", "", ""]   // the page each slot holds (fixed slots: a page keeps its slot while cached)
    property var pageUsed: []                             // the cached pages, the most recently opened last
    function touchPage(id, behind) { if (!id || id === "mixer") return
        const used = pageUsed.filter(function (p) { return p !== id }); if (behind) used.unshift(id); else used.push(id)
        const slots = pageSlots.slice(); if (slots.indexOf(id) < 0) {
            let k = -1; for (let i = 0; i < pageCacheMax; ++i) if (slots[i] === "") { k = i; break }
            if (k < 0) { for (let j = 0; j < used.length; ++j) { const v = used[j]; if (v !== id && v !== root.current) { k = slots.indexOf(v); used.splice(j, 1); break } } }
            // every slot held by a page the list does not know (it can not be let go by age): any page but the one shown goes, so the
            // page asked for always gets a slot (it was left with none, and the page area stayed empty)
            if (k < 0) for (let i = 0; i < pageCacheMax; ++i) if (slots[i] !== root.current) { k = i; const gone = slots[i]; const at = used.indexOf(gone); if (at >= 0) used.splice(at, 1); break }
            if (k < 0) return; slots[k] = id; pageSlots = slots }
        pageUsed = used }
    function clearPages() { pageSlots = ["", "", "", "", "", ""]; pageUsed = [] }
    onCurrentChanged: { touchPage(current); gcTimer.restart(); if (current === "mixer" && !mixerEver) mixerEver = true; if ((current === "mixer" || current === "home") && !engine.running) autoAudio() }
    Connections { target: engine; function onStateChanged() { if (engine.running) root.autoFailed = false } }
    // WINDOWS MICROPHONE PRIVACY changed: the sound card restarts by itself, without the microphone (released at once) or with it again
    Connections { target: engine; function onMicPrivacyChanged() { if (engine.running) root.softRestart() } }
    Timer { interval: 1500; running: true; onTriggered: if (!engine.running) root.autoAudio() }   // the first page: the start-up auto start (main.cpp) had its chance; if nothing runs, try once more and tell
    function softRestart() { engine.stop(); engine.refreshDevices(); if (!settings.startLastDevice()) engine.autoStart(settings.defaultFrames); const c = root.current; root.current = "home"; root.current = c; clearPages(); touchPage(c); if (mixerEver) { mixerKeep.active = false; mixerKeep.active = true } root.bootOn = settings.bootAnimation && !noBoot }
    Shortcut { sequence: "Ctrl+Shift+R"; context: Qt.ApplicationShortcut; enabled: !root.setupLocked; onActivated: root.softRestart() }
    // THE PAGE LIST as one plain JS array, read once: engine.pages is a C++ list, and every index into it (engine.pages[i]) fetched the
    // whole list again; the accent and the title walk it on every page switch
    readonly property var pageList: { const ps = engine.pages, out = []; for (let i = 0; i < ps.length; ++i) out.push(ps[i]); return out }
    readonly property var pageById: { const m = {}; for (let i = 0; i < pageList.length; ++i) m[pageList[i].id] = pageList[i]; return m }
    function pageOf(id) { return pageById[id] || pageList[0] }

    // ZOOM IN / OUT: the whole console is drawn larger or smaller at once (no restart), keeping its layout; the window size stays
    readonly property real liveZoom: settings.liveZoom
    Shortcut { sequences: ["Ctrl+=", "Ctrl++", StandardKey.ZoomIn]; context: Qt.ApplicationShortcut; enabled: !root.setupLocked; onActivated: { settings.zoomIn(); zoomToast.show() } }
    Shortcut { sequences: ["Ctrl+-", StandardKey.ZoomOut]; context: Qt.ApplicationShortcut; enabled: !root.setupLocked; onActivated: { settings.zoomOut(); zoomToast.show() } }
    Shortcut { sequence: "Ctrl+0"; context: Qt.ApplicationShortcut; enabled: !root.setupLocked; onActivated: { settings.zoomReset(); zoomToast.show() } }
    NoticeCenter { id: notices; anchors.fill: parent; z: 94 }
    Rectangle { id: zoomToast; objectName: "zoomToast"; z: 95; anchors.horizontalCenter: parent.horizontalCenter; y: 64; radius: 8; color: Theme.card; border.color: Theme.cyan; opacity: 0
        width: ztT.implicitWidth + 28; height: 30; function show() { opacity = 1; ztHide.restart() }
        Behavior on opacity { NumberAnimation { duration: 160 } }
        Text { id: ztT; anchors.centerIn: parent; text: i18n.t("ZOOM", i18n.lang) + "  " + Math.round(root.liveZoom * 100) + " %   ·   Ctrl + / Ctrl - / Ctrl 0"; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 10; font.bold: true }
        Timer { id: ztHide; interval: 1400; onTriggered: zoomToast.opacity = 0 } }
    // RIGHT-CLICK ZOOM (1.27.3.17): a right-click anywhere opens the zoom menu (Zoom in / out / Actual size, 80 % to 200 %). On the pages
    // whose own controls use the right button (MIXER, ARRANGE, SAMPLES, the group faders, the dynamic EQ) the click goes to the page as before.
    MouseArea { id: zoomClick; objectName: "zoomRightClick"; parent: root.contentItem; anchors.fill: parent; z: 1000; acceptedButtons: Qt.RightButton
        enabled: !root.setupLocked
        onPressed: (m) => { if (["mixer", "arrange", "samples", "group", "dyn", "dyneq"].indexOf(root.current) >= 0) { m.accepted = false; return }
            zoomMenu.popup(zoomClick, m.x, m.y) } }
    Menu { id: zoomMenu; objectName: "zoomMenu"; parent: root.contentItem
        MenuItem { text: i18n.t("Zoom in", i18n.lang) + "   (Ctrl +)"; onTriggered: settings.zoomIn() }
        MenuItem { text: i18n.t("Zoom out", i18n.lang) + "   (Ctrl -)"; onTriggered: settings.zoomOut() }
        MenuItem { text: i18n.t("Actual size", i18n.lang) + "   (Ctrl 0)"; onTriggered: settings.zoomReset() }
        MenuSeparator {}
        MenuItem { text: "80 %"; onTriggered: settings.liveZoom = 0.8 }
        MenuItem { text: "90 %"; onTriggered: settings.liveZoom = 0.9 }
        MenuItem { text: "100 %"; onTriggered: settings.liveZoom = 1.0 }
        MenuItem { text: "110 %"; onTriggered: settings.liveZoom = 1.1 }
        MenuItem { text: "125 %"; onTriggered: settings.liveZoom = 1.25 }
        MenuItem { text: "150 %"; onTriggered: settings.liveZoom = 1.5 }
        MenuItem { text: "175 %"; onTriggered: settings.liveZoom = 1.75 }
        MenuItem { text: "200 %"; onTriggered: settings.liveZoom = 2.0 } }
    ColumnLayout {
        objectName: "zoomRoot"
        width: root.width / root.liveZoom; height: root.height / root.liveZoom; scale: root.liveZoom; transformOrigin: Item.TopLeft
        spacing: 0
        // Ctrl + wheel anywhere on the console zooms too
        WheelHandler { acceptedModifiers: Qt.ControlModifier; enabled: !root.setupLocked; onWheel: (e) => { if (e.angleDelta.y > 0) settings.zoomIn(); else if (e.angleDelta.y < 0) settings.zoomOut(); zoomToast.show() } }
        Rectangle {   // header
            Layout.fillWidth: true; implicitHeight: 60; color: Theme.chrome
            Songket { anchors.bottom: parent.bottom; width: parent.width; height: 7; unit: 14 }   // the songket band under the header
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14; anchors.bottomMargin: 6; spacing: 12
                Text { text: Theme.product.toUpperCase(); color: Theme.songket; font.family: Theme.mono; font.pixelSize: 15; font.weight: Font.Black; font.letterSpacing: 4 }
                Text { text: i18n.t("BY AMFB AUDIO", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8; font.letterSpacing: 2 }
                Row {   // FILE · VIEW · INFO: the menus of a desktop program, in the console's own look
                    objectName: "menuBar"; spacing: 2
                    component MenuBtn: Rectangle { property string label; property var menu; implicitWidth: mbT.implicitWidth + 18; height: 24; width: implicitWidth; radius: 4; color: (menu && menu.visible) || mbH.hovered ? Theme.ov(0.10) : "transparent"
                        Text { id: mbT; anchors.centerIn: parent; text: i18n.t(parent.label, i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; font.letterSpacing: 1 }
                        HoverHandler { id: mbH } MouseArea { anchors.fill: parent; onClicked: parent.menu.popup(parent, 0, parent.height + 2) } }
                    component MItem: MenuItem { font.family: Theme.mono; font.pixelSize: 10; implicitHeight: 26 }
                    MenuBtn { objectName: "menuFile"; label: i18n.t("FILE", i18n.lang); menu: fileMenu }
                    MenuBtn { objectName: "menuEdit"; label: i18n.t("EDIT", i18n.lang); menu: editMenu }
                    MenuBtn { objectName: "menuView"; label: i18n.t("VIEW", i18n.lang); menu: viewMenu }
                    MenuBtn { objectName: "menuTools"; label: i18n.t("TOOLS", i18n.lang); menu: toolsMenu }
                    MenuBtn { objectName: "menuInfo"; label: i18n.t("HELP", i18n.lang); menu: infoMenu }
                    Rectangle { objectName: "menuAbout"; implicitWidth: abT.implicitWidth + 18; height: 24; width: implicitWidth; radius: 4; color: abH.hovered || aboutPop.visible ? Theme.ov(0.10) : "transparent"   // ABOUT: straight to the About box
                        Text { id: abT; anchors.centerIn: parent; text: i18n.t("ABOUT", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; font.letterSpacing: 1 }
                        HoverHandler { id: abH } MouseArea { anchors.fill: parent; onClicked: aboutPop.open() } }
                    Menu { id: editMenu; objectName: "editMenu"; width: 260
                        MItem { text: i18n.t("Undo", i18n.lang); onTriggered: engine.undo() }
                        MItem { text: i18n.t("Redo", i18n.lang); onTriggered: engine.redo() }
                        MItem { text: i18n.t("Compare A / B", i18n.lang); onTriggered: engine.toggleAB() }
                        MenuSeparator {}
                        MItem { text: i18n.t("Mute all channels", i18n.lang); onTriggered: engine.muteAll(true) }
                        MItem { text: i18n.t("Unmute all channels", i18n.lang); onTriggered: engine.muteAll(false) }
                        MItem { text: i18n.t("Clear solo", i18n.lang); onTriggered: engine.clearSolo() }
                        MItem { text: i18n.t("Clear clip lamps", i18n.lang); onTriggered: engine.clearClips() } }
                    Menu { id: toolsMenu; objectName: "toolsMenu"; width: 260
                        MItem { objectName: "menuLive"; text: i18n.t("LIVE MODE (stream or guest)…", i18n.lang); onTriggered: root.say(engine.startLive(engine.selectedStrip)) }
                        MItem { objectName: "menuAutoLive"; text: (apps.autoLive ? "✓ " : "") + i18n.t("AUTO LIVE: start it when a streaming program opens", i18n.lang); onTriggered: apps.autoLive = !apps.autoLive }
                        MenuSeparator {}
                        MItem { text: i18n.t("Plug-ins", i18n.lang); onTriggered: root.current = "plugins" }
                        MItem { text: settings.extrasInstalled ? i18n.t("Plug-in Builder (separate app)…", i18n.lang) : i18n.t("Install AmF X1 Extras (Plug-in Builder)…", i18n.lang); onTriggered: { if (!settings.openPluginBuilder()) root.say(i18n.t("Install AmF X1 Extras (AmF-X1-Extras setup) for the Plug-in Builder, the plug-in shell, Hybrid and the web stack.", i18n.lang)) } }
                        MItem { text: i18n.t("Sound card", i18n.lang); onTriggered: root.current = "asio" }
                        MItem { text: i18n.t("Effects", i18n.lang); onTriggered: root.current = "fx" }
                        MItem { text: i18n.t("Mastering", i18n.lang); onTriggered: root.current = "master" }
                        MItem { text: i18n.t("Samples", i18n.lang); onTriggered: root.current = "samples" }
                        MenuSeparator {}
                        MItem { text: i18n.t("Volume Enhancer", i18n.lang); onTriggered: enhancer.open() }
                        MItem { text: i18n.t("Master Analyzer", i18n.lang); onTriggered: analyzer.open() }
                        MenuSeparator {}
                        MItem { text: i18n.t("Settings", i18n.lang); onTriggered: root.current = "sys" } }
                    Menu { id: fileMenu; objectName: "fileMenu"; width: 300
                        MItem { text: i18n.t("Save the console to a file", i18n.lang); onTriggered: { const f = settings.exportConsole(""); root.say(f !== "" ? i18n.t("Saved: ", i18n.lang) + f : i18n.t("The console could not be saved.", i18n.lang)) } }
                        MItem { text: i18n.t("Load the console from that file", i18n.lang); onTriggered: root.say(settings.importConsole("") ? i18n.t("The console was loaded from its file.", i18n.lang) : i18n.t("No saved console file was found.", i18n.lang)) }
                        MenuSeparator {}
                        MItem { text: i18n.t("Scenes", i18n.lang); onTriggered: root.current = "scenes" }
                        MItem { text: i18n.t("Presets", i18n.lang); onTriggered: root.current = "presets" }
                        MItem { text: i18n.t("Media files", i18n.lang); onTriggered: root.current = "media" }
                        MenuSeparator {}
                        MItem { text: i18n.t("Soft restart", i18n.lang) + "   Ctrl+Shift+R"; onTriggered: root.softRestart() }
                        }
                    Menu { id: viewMenu; objectName: "viewMenu"; width: 260
                        MItem { objectName: "menuZoomIn"; text: i18n.t("Zoom in", i18n.lang) + "   Ctrl +"; onTriggered: { settings.zoomIn(); zoomToast.show() } }
                        MItem { objectName: "menuZoomOut"; text: i18n.t("Zoom out", i18n.lang) + "   Ctrl -"; onTriggered: { settings.zoomOut(); zoomToast.show() } }
                        MItem { objectName: "menuZoomReset"; text: i18n.t("Actual size", i18n.lang) + "   Ctrl 0"; onTriggered: { settings.zoomReset(); zoomToast.show() } }
                        MItem { text: i18n.t("Mixer", i18n.lang); onTriggered: root.current = "mixer" }
                        MItem { text: i18n.t("Meters", i18n.lang); onTriggered: root.current = "meter" }
                        MItem { text: i18n.t("Routing", i18n.lang); onTriggered: root.current = "routing" }
                        MItem { text: i18n.t("XLR · Jacks · Apps", i18n.lang); onTriggered: root.current = "plugs" }
                        MItem { text: i18n.t("Connections", i18n.lang); onTriggered: root.current = "io" }
                        MItem { text: i18n.t("Network", i18n.lang); onTriggered: root.current = "network" }
                        MItem { text: i18n.t("Acoustics", i18n.lang); onTriggered: root.current = "acoustics" }
                        MenuSeparator {}
                        MItem { text: settings.darkTheme ? i18n.t("Light look", i18n.lang) : i18n.t("Dark look", i18n.lang); onTriggered: settings.darkTheme = !settings.darkTheme }
                        MItem { text: settings.colorMotion ? i18n.t("Colour motion: on", i18n.lang) : i18n.t("Colour motion: off", i18n.lang); onTriggered: settings.colorMotion = !settings.colorMotion }
                        MItem { text: (settings.tooltips ? "✓ " : "") + i18n.t("Tooltips", i18n.lang); onTriggered: settings.tooltips = !settings.tooltips }
                        MItem { text: root.visibility === Window.FullScreen ? i18n.t("Leave full screen", i18n.lang) : i18n.t("Full screen", i18n.lang); onTriggered: root.visibility = root.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen } }
                    Menu { id: infoMenu; objectName: "infoMenu"; width: 260
                        MItem { text: i18n.t("About this console", i18n.lang); onTriggered: aboutPop.open() }
                        MItem { text: i18n.t("Sound card in use", i18n.lang); onTriggered: root.say(engine.running ? engine.status + "\n\n" + engine.lastRoute : i18n.t("No sound card is running. Open one on CONNECTIONS, or use SOFT RESTART.", i18n.lang)) }
                        MItem { text: i18n.t("What's new", i18n.lang); onTriggered: whatsNew.open() }
                        MItem { text: i18n.t("Help", i18n.lang); onTriggered: root.current = "help" }
                        MItem { text: i18n.t("Licence and account", i18n.lang); onTriggered: root.current = "acct" } }
                }
                Item { Layout.fillWidth: true }
                TopStatus { visible: root.width >= 1400; compact: root.width < 1800; title: i18n.t(root.pageOf(root.current).text || "", i18n.lang); onGo: function (id) { root.current = id }
                    onSaid: function (t) { root.say(t) } }   // 1.27: page title, LOCK, clock, scene LOAD / SAVE, network
                Rectangle { implicitWidth: statusText.implicitWidth + 20; implicitHeight: 24; radius: 12; color: engine.running ? Qt.rgba(0.063, 0.725, 0.506, 0.15) : Qt.rgba(0.984, 0.749, 0.141, 0.12); border.color: engine.running ? Theme.emerald : Theme.amber
                    Text { id: statusText; anchors.centerIn: parent; text: engine.running ? i18n.t("ENGINE ON • ", i18n.lang) + engine.backend.toUpperCase() : i18n.t("ENGINE OFF", i18n.lang); color: engine.running ? Theme.emerald : Theme.amber; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    objectName: "enginePill"
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; enabled: !engine.busy; onClicked: { if (engine.running) engine.stop(); else settings.startLastDevice() } }   // ENGINE ON / OFF: one click
                    ToolTip.visible: epH.hovered; ToolTip.text: engine.running ? i18n.t("Click to stop the engine (the sound card is released)", i18n.lang) : i18n.t("Click to start the engine on the remembered sound card (or AUTO DETECT)", i18n.lang); HoverHandler { id: epH } }
                Rectangle { visible: engine.busy; implicitWidth: busyT.implicitWidth + 20; implicitHeight: 24; radius: 12; color: Qt.rgba(0.984, 0.749, 0.141, 0.14); border.color: Theme.amber   // a scan or a driver start is running: the console stays usable
                    Text { id: busyT; anchors.centerIn: parent; text: "⟳ " + i18n.t(engine.busyText(), i18n.lang) + " …"; color: Theme.amber; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } }
                Rectangle { implicitWidth: 26; implicitHeight: 26; radius: 13; color: Theme.cardRaised; border.color: Theme.line   // SOFT RESTART
                    Text { anchors.centerIn: parent; text: "↻"; color: Theme.cyan; font.pixelSize: 14; font.bold: true }
                    MouseArea { anchors.fill: parent; onClicked: root.softRestart() }
                    ToolTip.visible: srH.hovered; ToolTip.text: i18n.t("SOFT RESTART (Ctrl+Shift+R): scan the sound cards and start the engine again without closing the console", i18n.lang); HoverHandler { id: srH } }
                Rectangle {   // WHAT IS CONNECTED: the output's kind (headphones, speakers, interface ...) and the input's, with the channel counts
                    readonly property var io: { engine.running; engine.devices; return engine.ioInfo() }
                    visible: engine.running; implicitWidth: ioT.implicitWidth + 18; implicitHeight: 24; radius: 12; color: Theme.ov(0.06); border.color: Theme.lineSoft
                    Text { id: ioT; anchors.centerIn: parent; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; font.bold: true
                        text: Theme.kindIcon(parent.io.outKind === "digital" ? "speakers" : parent.io.outKind) + " " + i18n.t(Theme.outKindName(parent.io.outKind), i18n.lang) + Theme.kindNote(parent.io.outKind, parent.io.outName) + " · " + (parent.io.outputs || 0) + " " + i18n.t("OUT", i18n.lang) + (parent.io.digitalOut > 0 ? " · S/PDIF " + parent.io.digitalOut + "-" + (parent.io.digitalOut + 1) : "") + (parent.io.inputs > 0 ? "   " + Theme.kindIcon(parent.io.inKind) + " " + i18n.t(Theme.kindName(parent.io.inKind), i18n.lang) + " · " + parent.io.inputs + " " + i18n.t("IN", i18n.lang) : "   ⚠ " + i18n.t("NO INPUT", i18n.lang)) }
                    ToolTip.visible: ioH.hovered; ToolTip.text: (parent ? "" : "") + i18n.t("OUTPUT", i18n.lang) + ": " + (io.outName || "—") + "\n" + i18n.t("INPUT", i18n.lang) + ": " + (io.inName || "—") + "\n" + (io.blockMs ? io.blockMs.toFixed(1) + " ms / block" : ""); HoverHandler { id: ioH } }
                HeaderVolume { objectName: "headerVolume"; compact: root.width < 1300; onAppsClicked: appVolumePanel.open() }   // THE MASTER VOLUME KNOB, always in view
                Text { visible: root.width >= 1250; text: i18n.t("MASTER ", i18n.lang) + Theme.dbText(engine.telv("masterPeakDb", engine.meterTick)) + i18n.t(" dBFS", i18n.lang); color: engine.telv("masterClip", engine.meterTick) ? Theme.danger : Theme.muted; font.family: Theme.mono; font.pixelSize: 8 }
                Rectangle {   // UPDATES: a NEW badge when the signed feature feed has entries newer than what was last looked at; click = what's new
                    visible: updater.newFeatures > 0 || updater.state === "available"; implicitWidth: newTxt.implicitWidth + 16; implicitHeight: 22; radius: 11; color: Theme.orange
                    Text { id: newTxt; anchors.centerIn: parent; text: (updater.state === "available" ? i18n.t("UPDATE ", i18n.lang) + updater.latest : i18n.t("NEW", i18n.lang)) + (updater.newFeatures > 0 ? " · " + updater.newFeatures : ""); color: "#000"; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    MouseArea { anchors.fill: parent; onClicked: whatsNew.open() } }
                Rectangle { objectName: "noticeBell"; implicitWidth: nbT.implicitWidth + 14; implicitHeight: 22; radius: 11; color: notices.unread > 0 ? Theme.amber : Theme.cardRaised; border.color: Theme.line   // NOTIFICATIONS: the history
                    Text { id: nbT; anchors.centerIn: parent; text: notices.unread > 0 ? "◉ " + notices.unread : "◉"; color: notices.unread > 0 ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
                    MouseArea { anchors.fill: parent; onClicked: notices.toggle() }
                    ToolTip.visible: nbH.hovered; ToolTip.text: i18n.t("NOTIFICATIONS: what's new, clipping, device lost / connected, CPU overload, update ready, audio loop stopped", i18n.lang); HoverHandler { id: nbH } }
                Text { visible: root.width >= 1250; text: engine.edition.toUpperCase(); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                Rectangle { implicitWidth: 26; implicitHeight: 26; radius: 13; color: Theme.cardRaised; border.color: Theme.line   // THEME: dark / light
                    Text { anchors.centerIn: parent; text: settings.darkTheme ? "☾" : "☀"; color: settings.darkTheme ? Theme.amber : Theme.orange; font.pixelSize: 13 }
                    MouseArea { anchors.fill: parent; onClicked: settings.darkTheme = !settings.darkTheme }
                    ToolTip.visible: thH.hovered; ToolTip.text: settings.darkTheme ? i18n.t("Dark look (stage). Click for the light look.", i18n.lang) : i18n.t("Light look (daylight). Click for the dark look.", i18n.lang); HoverHandler { id: thH } }
                ComboBox {   // LANGUAGE: 80 languages; "auto" marks a machine translation
                    id: langBox; implicitWidth: 150; implicitHeight: 26; font.family: Theme.mono; font.pixelSize: 9
                    background: Rectangle { radius: 5; color: Theme.cardRaised; border.color: langBox.activeFocus ? Theme.amber : Theme.line }   // explicit: never the style's own light box
                    contentItem: Text { leftPadding: 8; rightPadding: 24; text: langBox.displayText; color: Theme.ink; font: langBox.font; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
                    model: i18n.languages; textRole: "name"
                    displayText: (i18n.languages.find(function (l) { return l.code === i18n.lang }) || { name: "English" }).name + (i18n.autoTranslated ? " (auto)" : "")
                    delegate: ItemDelegate { width: parent.width; text: i18n.t(modelData.name ?? "", i18n.lang) + (modelData.auto ? i18n.t("  · auto", i18n.lang) : ""); font.family: Theme.mono; font.pixelSize: 10 }
                    Component.onCompleted: currentIndex = i18n.languages.findIndex(function (l) { return l.code === i18n.lang })
                    onActivated: i18n.lang = i18n.languages[currentIndex].code
                }
            }
        }
        // A NEW VERSION: a banner until UPDATE NOW, LATER (back tomorrow) or SKIP THIS VERSION. Not on SOFTWARE UPDATE itself, which says it all.
        Rectangle { id: upBanner; objectName: "updateBanner"; Layout.fillWidth: true; implicitHeight: 34; visible: updater.noticeBanner && root.current !== "update"; color: Qt.rgba(Theme.orange.r, Theme.orange.g, Theme.orange.b, 0.16); border.color: Theme.orange
            component Key: Rectangle { id: bk; property string label; property bool solid: false; signal hit(); implicitWidth: bkT.implicitWidth + 18; implicitHeight: 22; radius: 7; color: solid ? Theme.orange : Theme.ov(0.08); border.color: Theme.orange
                gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(bk.color) } GradientStop { position: 1; color: Theme.btnBottom(bk.color) } }
                Text { id: bkT; anchors.centerIn: parent; text: i18n.t(bk.label, i18n.lang); color: bk.solid ? "#000" : Theme.ink; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: bk.hit() } }
            RowLayout { anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 10
                Text { text: "⟳"; color: Theme.orange; font.pixelSize: 14; font.bold: true }
                Text { objectName: "updateBannerText"; Layout.fillWidth: true; elide: Text.ElideRight; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true
                    text: "AmF X1 " + updater.latest + i18n.t(" is ready", i18n.lang) + (updater.state === "downloaded" ? i18n.t(" (downloaded and verified)", i18n.lang) : "") + (updater.notes.length ? "  ·  " + updater.notes[0] : "") }
                Key { objectName: "updateNow"; label: "UPDATE NOW"; solid: true; onHit: root.current = "update" }
                Key { objectName: "updateLater"; label: "LATER"; onHit: updater.remindLater(24) }
                Key { objectName: "updateSkip"; label: "SKIP THIS VERSION"; onHit: updater.skipThisVersion() } } }
        // ALERT: only when the automatic start found / opened no sound card (entering the MIXER or HOME tries it first): lead to CONNECTIONS
        Rectangle { Layout.fillWidth: true; implicitHeight: 30; visible: root.autoFailed && !engine.running && !engine.busy; color: Qt.rgba(0.984, 0.749, 0.141, 0.14); border.color: Theme.amber
            RowLayout { anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 10
                Text { text: "⚠"; color: Theme.amber; font.pixelSize: 13 }
                Text { Layout.fillWidth: true; text: i18n.t("No sound card could be opened automatically (none found, or all switched OFF): pick one on CONNECTIONS.", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; elide: Text.ElideRight }
                Rectangle { id: gb68; implicitWidth: Math.max(100, children[0].implicitWidth + 12); implicitHeight: 20; radius: 7; color: Theme.ov(0.1); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb68.color) } GradientStop { position: 1; color: Theme.btnBottom(gb68.color) } } border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: i18n.t("CONNECTIONS", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: root.current = "io" } } } }
        // NO SOUND, AND WHY: the two silent states a person cannot see at a glance, each with its one-click way out
        Rectangle { objectName: "masterSilentBanner"; Layout.fillWidth: true; implicitHeight: 30; visible: engine.running && engine.masterDb <= -60; color: Qt.rgba(0.94, 0.27, 0.27, 0.14); border.color: Theme.danger
            RowLayout { anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 10
                Text { text: "⊘"; font.pixelSize: 12 }
                Text { Layout.fillWidth: true; text: i18n.t("MASTER is at -inf: nothing is heard (and Windows' own sound is muted with it).", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; elide: Text.ElideRight }
                Rectangle { objectName: "raiseMasterBtn"; implicitWidth: Math.max(110, rmT.implicitWidth + 14); implicitHeight: 20; radius: 4; color: Theme.danger
                    Text { id: rmT; anchors.centerIn: parent; text: i18n.t("RAISE TO 0 dB", i18n.lang); color: "#fff"; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: engine.setMaster(0) } } } }
        // ONE VOICE: the same microphone arrived on inputs 1 and 2, so CH 1 was set to no input (the voice once, 6 dB less towards feedback)
        Rectangle { objectName: "oneVoiceBanner"; Layout.fillWidth: true; implicitHeight: 30; visible: engine.oneVoiceNote !== ""; color: Qt.rgba(0.133, 0.827, 0.933, 0.12); border.color: Theme.cyan
            RowLayout { anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 10
                Text { text: "◐"; color: Theme.cyan; font.pixelSize: 12 }
                Text { Layout.fillWidth: true; text: i18n.t(engine.oneVoiceNote, i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; elide: Text.ElideRight }
                Rectangle { objectName: "oneVoiceUndo"; implicitWidth: Math.max(70, ovT.implicitWidth + 14); implicitHeight: 20; radius: 4; color: Theme.ov(0.12); border.color: Theme.cyan
                    Text { id: ovT; anchors.centerIn: parent; text: i18n.t("UNDO", i18n.lang); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: engine.undoOneVoice() } } } }
        Rectangle { objectName: "inputSilentBanner"; Layout.fillWidth: true; implicitHeight: 30; visible: { engine.meterTick; return engine.inputMutedBySystem() } color: Qt.rgba(0.984, 0.749, 0.141, 0.14); border.color: Theme.amber
            RowLayout { anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 10
                Text { text: "⏚"; font.pixelSize: 12 }
                Text { Layout.fillWidth: true; text: i18n.t("The microphone gives exact silence: it is muted (mute key or Windows) or Windows microphone privacy blocks desktop apps.", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; elide: Text.ElideRight }
                Rectangle { id: gb69; implicitWidth: Math.max(120, mpT2.implicitWidth + 14); implicitHeight: 20; radius: 7; color: Theme.ov(0.1); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb69.color) } GradientStop { position: 1; color: Theme.btnBottom(gb69.color) } } border.color: Theme.amber
                    Text { id: mpT2; anchors.centerIn: parent; text: i18n.t("WINDOWS MIC PRIVACY…", i18n.lang); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Qt.openUrlExternally("ms-settings:privacy-microphone") } }
                Rectangle { id: gb70; implicitWidth: Math.max(110, ssT.implicitWidth + 14); implicitHeight: 20; radius: 7; color: Theme.ov(0.1); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb70.color) } GradientStop { position: 1; color: Theme.btnBottom(gb70.color) } } border.color: Theme.lineSoft
                    Text { id: ssT; anchors.centerIn: parent; text: i18n.t("SOUND SETTINGS…", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Qt.openUrlExternally("ms-settings:sound") } } } }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 0
            NavRail { Layout.fillHeight: true; pages: settings.spatialEnabled ? root.pageList : root.pageList.filter(function (p) { return p.id !== "surround" }); current: root.current; onPicked: function (id) { root.current = id } }
            Item {
                Layout.fillWidth: true; Layout.fillHeight: true
                id: pageArea; objectName: "pageArea"
                component PageSlot: Loader {
                    property int slot: 0
                    readonly property string pid: root.pageSlots[slot]
                    anchors.fill: parent
                    active: pid !== ""
                    visible: active && pid === root.current
                    // CLICK TO PAGE: the page is built over a few frames instead of in one blocking step, so the rail answers the click at
                    // once; the new page fades in when ready. (The tests build synchronously unless they ask for this.)
                    asynchronous: asyncPages
                    opacity: status === Loader.Ready ? 1 : 0
                    Behavior on opacity { enabled: asyncPages && !graphics.lowPower; NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
                    sourceComponent: pid !== "" ? pageArea.pageComponent(pid) : null
                    Binding { target: root; property: "pageStatus"; value: status; when: visible; restoreMode: Binding.RestoreNone }
                    onVisibleChanged: if (visible && item && typeof item.pageShown === "function") item.pageShown()   // shown again from the cache: the page reads its data again, as a fresh one would
                }
                PageSlot { slot: 0 }
                PageSlot { slot: 1 }
                PageSlot { slot: 2 }
                PageSlot { slot: 3 }
                PageSlot { slot: 4 }
                PageSlot { slot: 5 }
                function pageComponent(id) {
                    switch (id) {
                    case "home": return homeC; case "frame": return frameC; case "delay": return delayC; case "cloud": return cloudC; case "cascade": return cascadeC; case "mixer": return null; case "dsp": return toneC; case "rtaeq": return rtaEqC; case "bluetooth": return bluetoothC; case "io": return connC; case "plugs": return plugsC;
                    case "cinema": return cinemaC; case "meter": return levelsC; case "score": return scoreC; case "amp": return ampC; case "assistant": return assistantC; case "store": return storeC; case "streaming": return streamingC; case "update": return updateC; case "lufs": return loudC; case "sys": return settingsC; case "dyn": return compC; case "gate": return gateC; case "bus": return sendC; case "dca": return dcaC; case "assign": return assignC; case "scenes": return scenesC; case "presets": return presetsC; case "routing": return routingC; case "renew": return licenseC; case "arrange": return arrangeC; case "fx": return fxC; case "osc": return oscC; case "phase": return phaseC; case "miceq": return miceqC; case "live": return liveC; case "tools": return toolsC; case "protools": return proToolsC; case "calib": return calibC; case "boot": return bootC; case "help": return helpC; case "acct": return acctC; case "access": return accessC; case "admin": return adminC; case "ai": return aiC; case "engctl": return engctlC; case "plugins": return pluginsC; case "network": return networkC; case "media": return mediaC; case "samples": return samplesC; case "asio": return soundC; case "acoustics": return acousticsC; case "master": return masteringC; case "surround": return spatialC; default: return comingC
                    }
                }
                // BUILDING A PAGE: never an empty page area. Until the page is ready (the MIXER too, the longest to build) its name shows with
                // a line running along the top; a page that could not be built says so and offers to try again
                readonly property int shownStatus: root.current === "mixer" ? mixerKeep.status : root.pageStatus
                Item {
                    id: pageBusy; objectName: "pageBusy"; anchors.fill: parent; z: 50
                    visible: root.current !== "" && (pageArea.shownStatus === Loader.Loading || pageArea.shownStatus === Loader.Error || (root.current === "mixer" && !root.mixerEver))
                    readonly property bool failed: pageArea.shownStatus === Loader.Error
                    Rectangle { id: busyLine; visible: !pageBusy.failed; height: 2; color: Theme.orange; width: parent.width * 0.3; y: 0
                        SequentialAnimation on x { running: pageBusy.visible && !pageBusy.failed; loops: Animation.Infinite
                            NumberAnimation { from: -busyLine.width; to: pageBusy.width; duration: 700; easing.type: Easing.InOutQuad } } }
                    Column { anchors.centerIn: parent; spacing: 10
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: pageBusy.failed ? i18n.t("This page could not be opened", i18n.lang) : i18n.t("OPENING", i18n.lang) + " " + i18n.t(root.pageOf(root.current).text, i18n.lang) + " …"
                            color: pageBusy.failed ? Theme.amber : Theme.dim; font.family: Theme.mono; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.5 }
                        Rectangle { objectName: "pageRetry"; visible: pageBusy.failed; anchors.horizontalCenter: parent.horizontalCenter; implicitWidth: rtT.implicitWidth + 24; implicitHeight: 26; width: implicitWidth; height: implicitHeight; radius: 6; color: Theme.cardRaised; border.color: Theme.line
                            Text { id: rtT; anchors.centerIn: parent; text: i18n.t("TRY AGAIN", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.softRestart() } } }
                }
                // THE MIXER stays built once opened: coming back to it is instant (it took ~270 ms to rebuild 32 strips each visit).
                // Hidden, its meters and timers stop (they follow the page's visibility). A soft restart rebuilds it.
                Loader { id: mixerKeep; objectName: "mixerKeep"; anchors.fill: parent; asynchronous: asyncPages; active: root.mixerEver; visible: root.current === "mixer"; sourceComponent: mixerC
                    opacity: status === Loader.Ready ? 1 : 0; Behavior on opacity { enabled: asyncPages && !graphics.lowPower; NumberAnimation { duration: 110; easing.type: Easing.OutCubic } } }
                Component { id: frameC; FramePage {} }
                Component { id: homeC; HomePage { onGo: function (id) { root.current = id } } }
                Component { id: mixerC; MixerPage { onGo: function (id) { root.current = id } } }
                Component { id: toneC; TonePage {} }
                Component { id: rtaEqC; RtaEqPage {} }
                Component { id: bluetoothC; BluetoothPage {} }
                Component { id: connC; ConnectionsPage {} }
                Component { id: plugsC; PlugsPage {} }
                Component { id: levelsC; LevelsPage {} }
                Component { id: scoreC; ScorePage { onGo: function (id) { root.current = id } } }
                Component { id: ampC; AmpPage { onGo: function (id) { root.current = id } } }
                Component { id: assistantC; AssistantPage { onGo: function (id) { root.current = id } } }
                Component { id: storeC; StorePage { onGo: function (id) { root.current = id } } }
                Component { id: loudC; LoudnessPage {} }
                Component { id: settingsC; SettingsPage {} }
                Component { id: compC; CompressorPage {} }
                Component { id: gateC; GatePage {} }
                Component { id: sendC; SendToPage {} }
                Component { id: dcaC; GroupFadersPage {} }
                Component { id: assignC; AssignPage {} }
                Component { id: scenesC; ScenesPage {} }
                Component { id: presetsC; PresetsPage {} }
                Component { id: routingC; RoutingPage {} }
                Component { id: licenseC; LicensePage {} }
                Component { id: arrangeC; ArrangePage {} }
                Component { id: fxC; EffectsPage {} }
                Component { id: oscC; WaveformPage {} }
                Component { id: phaseC; PhasePage {} }
                Component { id: miceqC; MicEqPage {} }
                Component { id: liveC; LiveSourcesPage {} }
                Component { id: toolsC; ToolsPage {} }
                Component { id: proToolsC; ProToolsPage {} }
                Component { id: calibC; CalibratePage {} }
                Component { id: bootC; DiagnosticsPage {} }
                Component { id: helpC; HelpPage { onGo: function (id) { root.current = id } } }
                Component { id: acctC; AccountPage {} }
                Component { id: accessC; AccessPage {} }
                Component { id: adminC; AdminPage {} }
                Component { id: aiC; AiMixPage {} }
                Component { id: engctlC; EngineControlPage {} }
                Component { id: delayC; DelayPage {} }
                Component { id: cloudC; CloudPage {} }
                Component { id: cascadeC; CascadePage {} }
                Component { id: pluginsC; PluginsPage {} }
                Component { id: networkC; NetworkPage {} }
                Component { id: mediaC; MediaPage {} }
                Component { id: samplesC; SamplesPage {} }
                Component { id: streamingC; StreamingPage {} }
                Component { id: updateC; UpdatePage {} }
                Component { id: soundC; SoundCardPage {} }
                Component { id: acousticsC; AcousticsPage {} }
                Component { id: masteringC; MasteringPage {} }
                Component { id: spatialC; SpatialPage {} }
                Component { id: cinemaC; CinemaPage {} }
                Component { id: comingC; ComingPage { page: root.pageOf(root.current) } }
            }
        }
    }
    function say(text) { sayText.text = text; sayPop.open() }
    function openEnhancer() { enhancer.open() }
    function openAudioSettings() { audioSettings.open() }
    // Presses every entry of FILE, VIEW and INFO (not Quit, Soft restart or Full screen, which would end or reshape the test) and says which did not do its job.
    function menuSelfTest() {
        const bad = [], keepPage = root.current, pages = { "Plug-ins": "plugins", "Sound card": "asio", "Effects": "fx", "Mastering": "master", "Samples": "samples", "Settings": "sys", "Scenes": "scenes", "Presets": "presets", "Media files": "media", "Mixer": "mixer", "Meters": "meter", "Routing": "routing", "Connections": "io", "Network": "network", "Acoustics": "acoustics", "Help": "help", "Licence and account": "acct" }
        let pressed = 0
        const pops = [sayPop, aboutPop, whatsNew, enhancer, analyzer], shut = function () { for (const p of pops) p.close() }
        for (const m of [fileMenu, editMenu, viewMenu, toolsMenu, infoMenu]) for (let i = 0; i < m.count; ++i) {
            const it = m.itemAt(i); if (!it || !it.text) continue
            const t = it.text; if (t.indexOf("Soft restart") === 0 || t.indexOf("ull screen") > 0) continue
            ++pressed; shut()
            if (pages[t] !== undefined) { root.current = "home"; it.triggered(); if (root.current !== pages[t]) bad.push(t + " -> " + root.current) }
            else if (t === "Light look" || t === "Dark look") { const d = settings.darkTheme; it.triggered(); if (settings.darkTheme === d) bad.push(t); settings.darkTheme = d }
            else if (t.indexOf("Colour motion") === 0) { const c = settings.colorMotion; it.triggered(); if (settings.colorMotion === c) bad.push(t); settings.colorMotion = c }
            else if (t.indexOf("Tooltips") >= 0) { const d = settings.tooltips; it.triggered(); if (settings.tooltips === d) bad.push(t); settings.tooltips = d }
            else if (t.indexOf("Zoom in") === 0 || t.indexOf("Zoom out") === 0 || t.indexOf("Actual size") === 0) { const z = settings.liveZoom; settings.liveZoom = 1.0; it.triggered()
                const want = t.indexOf("Zoom in") === 0 ? 1.1 : t.indexOf("Zoom out") === 0 ? 0.9 : 1.0; if (Math.abs(settings.liveZoom - want) > 0.001) bad.push(t + " -> " + settings.liveZoom); settings.liveZoom = z }
            else if (t.indexOf("LIVE MODE") === 0) { it.triggered(); if (!engine.liveMode) bad.push(t); engine.stopLive(); if (engine.liveMode) bad.push(t + " (stop)") }
            else if (t.indexOf("AUTO LIVE") >= 0) { const d = apps.autoLive; it.triggered(); if (apps.autoLive === d) bad.push(t); apps.autoLive = d }
            else if (t === "Volume Enhancer") { it.triggered(); if (!enhancer.opened && !enhancer.visible) bad.push(t) }
            else if (t === "Master Analyzer") { it.triggered(); if (!analyzer.opened && !analyzer.visible) bad.push(t) }
            else if (t === "Mute all channels") { it.triggered(); if (!engine.stripAt(3, engine.stripTick).mute) bad.push(t) }
            else if (t === "Unmute all channels") { it.triggered(); if (engine.stripAt(3, engine.stripTick).mute) bad.push(t) }
            else if (t === "Undo" || t === "Redo" || t === "Compare A / B" || t === "Clear solo" || t === "Clear clip lamps") { it.triggered() }   // must run without an error; their effect is checked in the engine's own tests
            else if (t === "About this console") { it.triggered(); if (!aboutPop.opened && !aboutPop.visible) bad.push(t) }
            else if (t === "What's new") { it.triggered(); if (!whatsNew.opened && !whatsNew.visible) bad.push(t) }
            else if (t === "Save the console to a file") { sayText.text = ""; it.triggered(); if (sayText.text.indexOf("Saved: ") !== 0) bad.push(t + ": " + sayText.text) }
            else if (t === "Load the console from that file") { sayText.text = ""; it.triggered(); if (sayText.text.indexOf("was loaded") < 0) bad.push(t + ": " + sayText.text) }
            else if (t === "Sound card in use") { sayText.text = ""; it.triggered(); if (sayText.text === "") bad.push(t) }
            else if (t.indexOf("Plug-in Builder") === 0 || t.indexOf("Install AmF X1 Extras") === 0) { if (typeof settings.openPluginBuilder !== "function") bad.push(t) }   // starts another program: only checked to be wired
            else bad.push("not covered: " + t)
        }
        shut(); root.current = keepPage
        if (pressed < 33) bad.push("only " + pressed + " menu entries found")
        return bad
    }
    function openAnalyzer() { analyzer.open() }
    // a VST's own interface inside the console (PluginDock); where that is not possible, its floating window
    function openPluginDock(strip, slot, title) { const r = plugDock.openFor(strip, slot, title); if (r.ok) return ""; return engine.openPluginWindow(strip, slot) ? "" : (r.note || "This plug-in did not open a window.") }
    PluginDock { id: plugDock }
    MasterAnalyzer { id: analyzer }   // AMFB MASTER ANALYZER: opened from the master strip's ANALYZER button
    AudioSettings { id: audioSettings }   // AUDIO / MIDI SETTINGS: opened from the SOUND CARD page
    VolumeEnhancer { id: enhancer }   // AMFB VOLUME ENHANCER: opened from the master strip's ENHANCER button
    AppVolumePanel { id: appVolumePanel; objectName: "appVolumePanel"; onShowCapture: root.current = "media" }   // PER-APP VOLUME and the VOLUME KEYS
    TrayPopup { id: trayPopup; objectName: "trayPopup"; onOpenConsole: { if (root.visibility === Window.Minimized) root.showNormal(); else root.show(); root.raise(); root.requestActivate() } }
    Connections { target: volume; function onPopupRequested(x, y) { trayPopup.popAt(x, y) } }
    Popup { id: sayPop; objectName: "sayPop"; modal: true; anchors.centerIn: parent; width: Math.min(560, root.width - 80); padding: 18
        background: Rectangle { radius: 10; color: Theme.cardSolid; border.color: Theme.line }
        contentItem: Column { spacing: 12
            Text { id: sayText; width: parent.width; wrapMode: Text.WordWrap; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 10 }
            Rectangle { width: 70; height: 24; radius: 4; color: Theme.amber; Text { anchors.centerIn: parent; text: i18n.t("OK", i18n.lang); color: "#000"; font.family: Theme.mono; font.pixelSize: 9; font.bold: true } MouseArea { anchors.fill: parent; onClicked: sayPop.close() } } } }
    Popup { id: aboutPop; objectName: "aboutPop"; modal: true; anchors.centerIn: parent; width: Math.min(520, root.width - 80); padding: 22
        readonly property var io: { engine.running; return engine.ioInfo() }
        background: Rectangle { radius: 10; color: Theme.cardSolid; border.color: Theme.line }
        contentItem: Column { spacing: 8
            Text { text: Theme.product.toUpperCase(); color: Theme.orange; font.family: Theme.mono; font.pixelSize: 20; font.weight: Font.Black; font.letterSpacing: 5 }
            Text { text: i18n.t("BY AMFB AUDIO", i18n.lang) + "  ·  " + i18n.t("version ", i18n.lang) + appVersion + "  ·  build " + buildStamp + " UTC"; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 10 }
            Rectangle { width: parent.width; height: 1; color: Theme.lineSoft }
            Text { width: parent.width; wrapMode: Text.WordWrap; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9
                text: i18n.t("Engine: ", i18n.lang) + (engine.running ? engine.status : i18n.t("off", i18n.lang)) }
            Text { visible: engine.running; width: parent.width; wrapMode: Text.WordWrap; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9
                text: i18n.t("Output: ", i18n.lang) + (aboutPop.io.outName || "—") + "\n" + i18n.t("Input: ", i18n.lang) + (aboutPop.io.inName || "—") }
            Text { width: parent.width; wrapMode: Text.WordWrap; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8
                text: i18n.t("ASIO is a trademark and software of Steinberg Media Technologies GmbH. VST is a trademark of Steinberg Media Technologies GmbH. Third-party licences are in the licenses folder next to the program.", i18n.lang) }
            Rectangle { width: 70; height: 24; radius: 4; color: Theme.amber; Text { anchors.centerIn: parent; text: i18n.t("OK", i18n.lang); color: "#000"; font.family: Theme.mono; font.pixelSize: 9; font.bold: true } MouseArea { anchors.fill: parent; onClicked: aboutPop.close() } } } }
    Popup {   // WHAT'S NEW: the feature feed from the signed manifest, newest first
        id: whatsNew; modal: true; anchors.centerIn: parent; width: Math.min(640, root.width - 80); height: Math.min(520, root.height - 80); padding: 18
        background: Rectangle { radius: 12; color: Theme.cardSolid; border.color: Theme.line }
        onOpened: updater.markFeaturesSeen()
        ColumnLayout { anchors.fill: parent; spacing: 10
            RowLayout { Text { text: i18n.t("WHAT'S NEW", i18n.lang); color: Theme.orange; font.family: Theme.mono; font.pixelSize: 12; font.bold: true; font.letterSpacing: 2 } Item { Layout.fillWidth: true }
                Text { text: i18n.t("THIS VERSION ", i18n.lang) + updater.current; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 } }
            Text { visible: updater.state === "available"; text: updater.message; color: Theme.amber; font.family: Theme.mono; font.pixelSize: 9; Layout.fillWidth: true; wrapMode: Text.WordWrap }
            Flickable { Layout.fillWidth: true; Layout.fillHeight: true; contentHeight: feedCol.implicitHeight; clip: true
                ColumnLayout { id: feedCol; width: parent.width; spacing: 8
                    Text { visible: updater.features.length === 0; text: i18n.t("No feature feed yet: CHECK NOW on SETTINGS reads the signed manifest.", i18n.lang); color: Theme.muted; font.family: Theme.sans; font.pixelSize: 11 }
                    Repeater { model: updater.features; delegate: ColumnLayout { Layout.fillWidth: true; spacing: 3
                        RowLayout { Text { text: modelData.version; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 10; font.bold: true } Text { text: modelData.date + "  " + i18n.t(modelData.title ?? "", i18n.lang); color: Theme.muted; font.family: Theme.sans; font.pixelSize: 11 } }
                        Repeater { model: modelData.items; delegate: Text { Layout.fillWidth: true; text: "• " + modelData; color: Theme.ink; font.family: Theme.sans; font.pixelSize: 11; wrapMode: Text.WordWrap } } } } } }
            RowLayout { Item { Layout.fillWidth: true }
                Text { visible: updater.state === "downloading"; text: i18n.t("DOWNLOADING ", i18n.lang) + updater.progress + " %"; color: Theme.amber; font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
                Rectangle { id: gb71; visible: updater.canInstall; implicitWidth: instT.implicitWidth + 24; implicitHeight: 24; radius: 7; color: Theme.emerald; gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb71.color) } GradientStop { position: 1; color: Theme.btnBottom(gb71.color) } } Text { id: instT; anchors.centerIn: parent; text: i18n.t("INSTALL AND RESTART", i18n.lang); color: "#000"; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: updater.installAndRestart() } }
                Rectangle { id: gb72; visible: updater.state === "downloaded" && !updater.canInstall; implicitWidth: 150; implicitHeight: 24; radius: 7; color: Theme.ov(0.1); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb72.color) } GradientStop { position: 1; color: Theme.btnBottom(gb72.color) } } border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: i18n.t("OPEN DOWNLOAD FOLDER", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: updater.openDownloadFolder() } }
                Rectangle { id: gb73; visible: updater.state === "available" && updater.file.url !== undefined; implicitWidth: 120; implicitHeight: 24; radius: 7; color: Theme.amber; gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb73.color) } GradientStop { position: 1; color: Theme.btnBottom(gb73.color) } } Text { anchors.centerIn: parent; text: i18n.t("DOWNLOAD", i18n.lang); color: "#000"; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: updater.download() } }
                Rectangle { id: gb74; implicitWidth: Math.max(80, children[0].implicitWidth + 12); implicitHeight: 24; radius: 7; color: Theme.ov(0.1); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb74.color) } GradientStop { position: 1; color: Theme.btnBottom(gb74.color) } } border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: i18n.t("CLOSE", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: whatsNew.close() } } } } }
    property bool bootOn: settings.bootAnimation && !noBoot   // noBoot: the smoke / shots run without it
    Loader { anchors.fill: parent; z: 200; active: root.bootOn; sourceComponent: BootSplash { onDone: root.bootOn = false } }
    Rectangle {   // UPDATING: the console is about to close; the setup installs and starts it again (like a mixer's firmware update)
        anchors.fill: parent; z: 300; visible: updater.state === "installing"; color: Theme.obsidian
        MouseArea { anchors.fill: parent }
        Column { anchors.centerIn: parent; spacing: 16
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: Theme.product.toUpperCase(); color: Theme.orange; font.family: Theme.mono; font.pixelSize: 40; font.weight: Font.Black; font.letterSpacing: 6 }
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: i18n.t("UPDATING TO ", i18n.lang) + updater.latest; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 16; font.bold: true; font.letterSpacing: 3 }
            Rectangle { anchors.horizontalCenter: parent.horizontalCenter; width: 320; height: 4; radius: 2; color: Theme.ov(0.12); clip: true
                Rectangle { width: 90; height: 4; radius: 2; color: Theme.orange; NumberAnimation on x { from: -90; to: 320; duration: 1100; loops: Animation.Infinite; running: updater.state === "installing" } } }
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: i18n.t("The console closes, installs and starts again by itself. Do not switch the computer off.", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 10 } } }
    Rectangle {   // back from an update: one line at the bottom until it is clicked
        z: 150; visible: updater.justUpdated !== "" || updater.failedUpdate !== ""; anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter; anchors.bottomMargin: 18; width: updT.implicitWidth + 60; height: 34; radius: 17
        color: updater.failedUpdate !== "" ? Theme.danger : Theme.emerald
        Text { id: updT; anchors.centerIn: parent; color: "#000"; font.family: Theme.mono; font.pixelSize: 10; font.bold: true
            text: updater.failedUpdate !== "" ? i18n.t("The update to ", i18n.lang) + updater.failedUpdate + i18n.t(" did not complete: this is still ", i18n.lang) + updater.current : i18n.t("UPDATED TO ", i18n.lang) + updater.justUpdated + "  ·  " + i18n.t("click to see what is new", i18n.lang) }
        MouseArea { anchors.fill: parent; onClicked: { const ok = updater.failedUpdate === ""; updater.acknowledgeUpdate(); if (ok) whatsNew.open() } } }
    // LIVE SCREEN: all that is shown in LIVE MODE. The console behind it is covered and takes no clicks or keys; leaving needs the console's
    // PIN, so a guest at the desk (or a stream running unattended) cannot change the mix. The sound and the watchdog carry on underneath.
    Rectangle { id: liveScreen; objectName: "liveScreen"; anchors.fill: parent; z: 90; visible: engine.liveMode; color: Theme.obsidian
        readonly property var m: visible ? (engine.meterTick, engine.meterAt(engine.liveStrip)) : ({}); readonly property var st: visible ? engine.stripAt(engine.liveStrip, engine.stripTick) : ({})   // hidden (not in LIVE MODE): follows nothing
        property string note: ""; property bool asking: false
        function lvl(db) { return Math.max(0, Math.min(1, (db + 60) / 60)) }
        function arm() { if (Qt.platform.pluginName !== "offscreen") access.lock(); asking = false; note = "" }   // the tests look at the screen without locking their own console
        onVisibleChanged: if (visible) arm()
        Component.onCompleted: if (visible) arm()
        MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: function (w) { w.accepted = true } }   // nothing behind is reachable
        focus: visible; Keys.onPressed: function (e) { e.accepted = true }
        Column { anchors.centerIn: parent; spacing: 18; width: Math.min(560, parent.width - 80)
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 12
                Rectangle { width: 18; height: 18; radius: 9; color: "#ef4444"; anchors.verticalCenter: parent.verticalCenter; SequentialAnimation on opacity { loops: Animation.Infinite; running: liveScreen.visible; NumberAnimation { to: 0.25; duration: 700 } NumberAnimation { to: 1; duration: 700 } } }
                Text { text: i18n.t("LIVE MODE", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 30; font.bold: true; font.letterSpacing: 6 } }
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 10
                   text: (apps.streamApp !== "" ? apps.streamApp + i18n.t(" is running. ", i18n.lang) : "") + i18n.t("The console runs by itself: the voice chain is on the microphone, the master is limited, the watchdog restarts the sound if the sound card stops. The controls are locked.", i18n.lang) }
            Repeater { model: [{ t: "MICROPHONE · CH " + (engine.liveStrip + 1), v: liveScreen.m.inDb ?? -120, c: Theme.cyan }, { t: "MASTER", v: liveScreen.visible ? engine.telv("masterPeakDb", engine.meterTick) : -120, c: Theme.orange }]
                delegate: Column { width: parent.width; spacing: 4
                    Row { width: parent.width; Text { width: parent.width - 90; text: i18n.t(modelData.t, i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; font.letterSpacing: 2 }
                        Text { width: 90; horizontalAlignment: Text.AlignRight; text: Theme.dbText(modelData.v) + " dBFS"; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 10 } }
                    Rectangle { width: parent.width; height: 12; radius: 6; color: Theme.deep; border.color: Theme.lineSoft
                        Rectangle { height: parent.height; radius: 6; width: parent.width * liveScreen.lvl(modelData.v); color: modelData.v > -1 ? "#ef4444" : modelData.c } } } }
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 12
                Rectangle { objectName: "liveMute"; width: 200; height: 46; radius: 8; color: liveScreen.st.mute ? "#ef4444" : Theme.ov(0.10); border.color: liveScreen.st.mute ? "#ef4444" : Theme.lineSoft
                    Text { anchors.centerIn: parent; text: liveScreen.st.mute ? i18n.t("MICROPHONE IS MUTED", i18n.lang) : i18n.t("MUTE MICROPHONE", i18n.lang); color: liveScreen.st.mute ? "#000" : Theme.ink; font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: engine.setMute(engine.liveStrip, !liveScreen.st.mute) } }   // the one control a guest keeps
                Rectangle { objectName: "liveUnlock"; width: 200; height: 46; radius: 8; color: Theme.ov(0.06); border.color: Theme.lineSoft
                    Text { anchors.centerIn: parent; text: i18n.t("UNLOCK AND STOP", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { liveScreen.asking = true; livePin.text = ""; livePin.forceActiveFocus() } } } }
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 8; visible: liveScreen.asking
                TextField { id: livePin; objectName: "livePin"; width: 160; echoMode: TextInput.Password; inputMethodHints: Qt.ImhDigitsOnly; maximumLength: 8; placeholderText: i18n.t("Console PIN", i18n.lang); font.family: Theme.mono
                    onAccepted: liveGo.go() }
                Rectangle { id: liveGo; width: 90; height: livePin.height; radius: 6; color: Theme.orange
                    function go() { if (access.unlock(livePin.text)) { liveScreen.note = ""; liveScreen.asking = false; root.say(engine.stopLive()) } else { liveScreen.note = i18n.t("Wrong PIN.", i18n.lang); livePin.text = "" } }
                    Text { anchors.centerIn: parent; text: i18n.t("UNLOCK", i18n.lang); color: "#000"; font.family: Theme.mono; font.pixelSize: 10; font.bold: true }
                    MouseArea { anchors.fill: parent; onClicked: liveGo.go() } } }
            Text { visible: liveScreen.note !== ""; anchors.horizontalCenter: parent.horizontalCenter; text: liveScreen.note; color: Theme.amber; font.family: Theme.mono; font.pixelSize: 10; font.bold: true } } }
    SetupPage { anchors.fill: parent; z: 100; visible: root.setupLocked; onFinished: { settings.finishSetup(); root.forceSetup = false; root.current = settings.startPage } }
}
