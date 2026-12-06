// MIXER: 32 strips in two pages of 16 (or all; with EXTEND packs or ULTIMATE up to 300 strips in pages of 16), each with colour, name, INPUT pick, pan, mute, solo, AI automix chip, ⋯ / right-click menu, fader (always, with the 8 AUX / 8 FX sends beside it in a send view), post-fader meter (bars or an analogue VU face), input meter, gain-reduction meter,
// DSP badges (GATE / EQ / X / COMP / LIM / DLY / Ø: lit when that stage is on, click to open its page for this channel), DCA / mute-group /
// sends readout; click a strip to select it and edit its whole chain in the side panel; the master and the MONITOR (control room: source, level, dim, mono, mute) on the right.
import QtQuick
import AmixOS   // this module: brings the Theme singleton (a plain directory import would see Theme as an ordinary type)
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    objectName: "mixerPage"
    property int bank: 0      // up to 32 strips: 0 = 1-16, 1 = 17-32, 2 = all. More (EXTEND, ULTIMATE): the page of 16, 0 .. 18
    readonly property bool big: engine.strips > 32
    onBigChanged: bank = 0
    property bool sidePanel: settings.channelPanelDefault
    // the meter clock while the page is on screen: kept alive but hidden, nothing here reads the meters
    property int tick: -1   // HELD while hidden (not dropped to -1): hiding and re-showing the page no longer resets and re-reads every meter twice
    Binding on tick { when: page.visible && page.live; value: engine.meterTick; restoreMode: Binding.RestoreNone }
    // RE-OPEN: the first frame of the cached page draws the meters as they were; they follow the engine again from the next frame, so the
    // 30-a-second meter work (every strip's VU, fader levels, the master) does not land inside the re-open frame
    property bool live: true
    Timer { id: liveT; interval: 60; onTriggered: page.live = page.visible }   // the meters follow again just after the re-open frame
    readonly property bool vuMode: settings.vuStyle === "analog"       // bar meters or analogue VU faces on every strip and the master
    // the least height a strip is drawn at (its keys, VU and a usable fader); a shorter window scrolls the strips
    // FIT THE VIEW: a strip gives up what it can do without before its fader leaves the view. Its name, pan, keys and a fader of a usable
    // height take about 380 px; the room above that goes, in this order, to the STACK (slots 1-4), the easy keys (louder, quieter, 0,
    // back) and the big VU (as tall as what is left, gone under 60 px; the thin IN / OUT / GR meters beside the fader stay). Only a
    // strip that still does not fit then scrolls.
    readonly property bool roomStack: stripViewH >= 470
    readonly property int stripMinH: Math.max(simple ? 400 : 520, stripNeed)
    property int stripNeed: 0   // the tallest shown strip asks for (its keys and a fader of a usable height); reset when SIMPLE / FULL changes
    onSimpleChanged: remeasure()
    // THE ROOM THE STRIPS HAVE (the height of their view, not of a strip): what a strip shows is decided from this. It used to be decided
    // from the strip's own height, which the strip itself had made taller: once the window had been tall (maximised, then restored) the
    // TONE knobs stayed, the strips stayed some 900 px tall in a 600 px view and the faders were left below the bottom edge for good.
    property int stripViewH: 0
    property int needTick: 0
    function remeasure() { stripNeed = 0; needTick++ }   // the strips say again what they need (it only ever grew before)
    onStripViewHChanged: Qt.callLater(remeasure)
    // the MONITOR DESK takes a fixed 232 px column; under 1400 px of page width it folds away by itself (MONITOR still opens it)
    readonly property bool monitorFits: width >= 1400
    property bool monitorAsked: false
    readonly property bool monitorShown: monitorPanel && (monitorFits || monitorAsked)
    property bool monitorPanel: settings.monitorPanelDefault   // the control-room section next to the master
    property int rackBank: 0                           // which ten slots of the rack are shown (PRO and up have more than ten)
    property bool plugs: false                         // PLUG IN ▾: XLR / jacks / apps under the action bar
    property bool rack: settings.rackDefault           // the PLUGIN RACK of the selected channel, under the action bar
    property bool rackCompact: settings.rackCompactDefault   // one line of chips instead of the cards
    // THE STACK: the first four plug-in slots of a channel, on the strip itself, numbered in the order the sound passes them (1 -> 2 -> 3 -> 4).
    // They are the same slots as 01-04 of the PLUGIN RACK. Empty slot: click to choose (REMBAX Audio and AMFBIX Audio plug-ins first, by brand).
    // Filled slot: click opens it, right-click the menu (bypass, clear, replace). Violet = on, grey = bypassed, amber = waiting for its file.
    component StripStack: Column { id: sk; property int strip: 0; property var plugs: []; spacing: 1
        signal pick(int slot, bool full, Item at)
        Text { width: sk.width; horizontalAlignment: Text.AlignHCenter; text: i18n.t("STACK", i18n.lang) + "  1 › 2 › 3 › 4"; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 6; font.bold: true; font.letterSpacing: 1; elide: Text.ElideRight }
        Repeater { model: 4
            delegate: Rectangle { id: sl; objectName: "stack" + sk.strip + "_" + (index + 1); width: sk.width; height: 12; radius: 3
                readonly property var p: sk.plugs && sk.plugs.length > index ? sk.plugs[index] : null
                readonly property bool full: !!(p && p.kind)
                readonly property string brand: !full ? "" : /rembax/i.test(p.name) ? "REMBAX" : /amfbix/i.test(p.name) ? "AMFBIX" : ""
                color: !full ? Theme.ov(slH.hovered ? 0.12 : 0.05) : p.pending ? Qt.rgba(0.984, 0.749, 0.141, 0.16) : p.bypass ? Theme.ov(0.05) : Qt.rgba(0.6, 0.4, 1, slH.hovered ? 0.34 : 0.22)
                border.width: 1; border.color: !full ? Theme.lineSoft : p.pending ? Theme.amber : p.bypass ? Theme.lineSoft : "#a78bfa"
                Text { id: slN; x: 3; anchors.verticalCenter: parent.verticalCenter; text: index + 1; color: sl.full && !sl.p.bypass ? "#a78bfa" : Theme.dim; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                Text { anchors.left: slN.right; anchors.leftMargin: 3; anchors.right: parent.right; anchors.rightMargin: 2; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight
                    text: sl.full ? i18n.t(sl.p.name ?? "", i18n.lang) : "+ " + i18n.t("add", i18n.lang); color: !sl.full ? Theme.dim : sl.p.pending ? Theme.amber : sl.p.bypass ? Theme.muted : Theme.ink; font.family: Theme.mono; font.pixelSize: 7; font.bold: sl.full }
                HoverHandler { id: slH; cursorShape: Qt.PointingHandCursor }
                ToolTip.visible: slH.hovered; ToolTip.delay: 500
                ToolTip.text: i18n.t("STACK ", i18n.lang) + (index + 1) + ": " + (sl.full ? i18n.t(sl.p.name ?? "", i18n.lang) + (sl.p.bypass ? i18n.t(" (bypassed)", i18n.lang) : "") + i18n.t("  ·  click: open  ·  right-click: menu", i18n.lang) : i18n.t("empty  ·  click: add a plug-in", i18n.lang))
                MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton; onClicked: function (m) { sk.pick(index, sl.full && m.button === Qt.LeftButton, sl) } } } } }
    // a click on a stack slot. open: the slot is filled and was left-clicked (its own window, or the AMFB panel); otherwise the stack menu
    function stackPick(strip, slot, open, at) {
        engine.selectedStrip = strip
        const p = engine.plugins(strip)[slot]
        if (open && p && p.kind) { if (p.builtIn) { chooser.slot = slot; chooser.open(); return } if (!(p.vst && !p.pending && engine.openPluginWindow(strip, slot))) plugEd.openFor(strip, slot, p.kind, p.name); return }
        stackMenu.strip = strip; stackMenu.slot = slot; stackMenu.full = !!(p && p.kind); stackMenu.bypassed = !!(p && p.bypass)
        const pt = at ? at.mapToItem(page, 0, at.height) : Qt.point(40, 80); stackMenu.popup(page, Math.min(pt.x, page.width - stackMenu.width - 4), Math.min(pt.y, page.height - 260))
    }
    component ModKey: Rectangle { id: mk; property string label; property bool lit: false; property color tint: Theme.cyan; readonly property color ht: Theme.harm(tint); property color litText: "#000"; signal clicked()
        implicitWidth: 56; implicitHeight: 24; radius: 8; color: lit ? ht : Theme.ov(0.06); border.width: 1; border.color: lit ? Qt.rgba(ht.r, ht.g, ht.b, 0.9) : (mkH.hovered ? Qt.rgba(ht.r, ht.g, ht.b, 0.55) : Theme.lineSoft)
        gradient: Gradient { GradientStop { position: 0; color: mk.lit ? Qt.rgba(mk.ht.r, mk.ht.g, mk.ht.b, 0.85) : Theme.ov(mkH.hovered ? 0.11 : 0.07) } GradientStop { position: 1; color: mk.lit ? Qt.rgba(mk.ht.r, mk.ht.g, mk.ht.b, 0.62) : Theme.ov(0.03) } }
        Rectangle { anchors.fill: parent; anchors.margins: 1; radius: 7; color: "transparent"; border.width: 1; border.color: Qt.rgba(1, 1, 1, mk.lit ? 0.30 : 0.06) }
        Text { anchors.centerIn: parent; text: i18n.t(mk.label, i18n.lang); color: mk.lit ? mk.litText : Qt.rgba(mk.ht.r, mk.ht.g, mk.ht.b, 0.85); font.family: Theme.mono; font.pixelSize: 8; font.bold: true; font.letterSpacing: 0.5 }
        HoverHandler { id: mkH; cursorShape: Qt.PointingHandCursor }
        MouseArea { anchors.fill: parent; onClicked: mk.clicked() } }
    component ModPanel: Rectangle { id: mp; property color tint: Theme.orange; default property alias body: mpCol.data
        radius: 14; color: Theme.card; border.width: 1; border.color: Qt.rgba(tint.r, tint.g, tint.b, 0.65)
        Rectangle { anchors.fill: parent; radius: parent.radius   // the module's glow: strong at the top, fading down
            gradient: Gradient { GradientStop { position: 0; color: Qt.rgba(mp.tint.r, mp.tint.g, mp.tint.b, 0.30) } GradientStop { position: 0.28; color: Qt.rgba(mp.tint.r, mp.tint.g, mp.tint.b, 0.07) } GradientStop { position: 1; color: Qt.rgba(mp.tint.r, mp.tint.g, mp.tint.b, 0.12) } } }
        Rectangle { anchors.top: parent.top; anchors.horizontalCenter: parent.horizontalCenter; anchors.topMargin: 1; width: parent.width * 0.6; height: 3; radius: 2; color: mp.tint; opacity: 0.9 }
        ColumnLayout { id: mpCol; anchors.fill: parent; anchors.margins: 9; anchors.topMargin: 10; spacing: 6 } }
    // A MODERN KEY: rounded, flat, a soft light along the top; it glows in its colour when on, lights its edge under the pointer and
    // dips a little when pressed. Used for MUTE / SOLO, the easy keys and MORE on every strip.
    component MKey: Rectangle { id: mkey; property string label; property string glyph: ""; property bool on: false; property bool half: false; property color hue: Theme.accent; property bool can: true; property string tip: ""; signal hit()
        implicitWidth: 28; implicitHeight: 26; radius: 9; opacity: can ? 1 : 0.38; scale: mkMa.pressed ? 0.94 : 1; Behavior on scale { NumberAnimation { duration: 70 } }
        color: on ? hue : half ? Qt.rgba(hue.r, hue.g, hue.b, 0.30) : (mkMa.containsMouse ? Theme.ov(0.16) : Theme.ov(0.09)); Behavior on color { ColorAnimation { duration: 110 } }
        border.width: 1; border.color: on || mkMa.containsMouse ? hue : Theme.line
        Rectangle { visible: mkey.on; anchors.centerIn: parent; width: parent.width + 8; height: parent.height + 8; radius: parent.radius + 4; z: -1; color: Qt.rgba(mkey.hue.r, mkey.hue.g, mkey.hue.b, 0.28) }   // the glow of a key that is on
        Rectangle { anchors.top: parent.top; anchors.horizontalCenter: parent.horizontalCenter; anchors.topMargin: 1; width: parent.width - 10; height: 1; radius: 1; color: Qt.rgba(1, 1, 1, mkey.on ? 0.55 : 0.14) }
        Text { anchors.centerIn: parent; text: mkey.glyph !== "" ? mkey.glyph : i18n.t(mkey.label, i18n.lang); color: mkey.on ? "#0b0f14" : Theme.ink; font.family: mkey.glyph !== "" ? Theme.sans : Theme.mono; font.pixelSize: mkey.glyph !== "" ? 13 : 9; font.bold: true; font.letterSpacing: mkey.glyph !== "" ? 0 : 0.6 }
        ToolTip.visible: mkey.tip !== "" && mkMa.containsMouse && settings.tooltips; ToolTip.delay: 300; ToolTip.text: mkey.tip
        MouseArea { id: mkMa; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; enabled: mkey.can; onClicked: mkey.hit() } }
    // A SECTION of the channel overview: a flat header bar with its title, as on a desk's channel screen
    component SectHead: Rectangle { property string title; property string link: ""; signal open()
        Layout.fillWidth: true; implicitHeight: 20; radius: 3; color: Theme.head
        Text { anchors.centerIn: parent; text: i18n.t(parent.title, i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; font.letterSpacing: 2 }
        Text { visible: parent.link !== ""; anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter; text: "›"; color: Theme.cyan; font.pixelSize: 13; font.bold: true }
        MouseArea { anchors.fill: parent; enabled: parent.link !== ""; cursorShape: Qt.PointingHandCursor; onClicked: page.go(parent.link) } }
    component Lamp: Rectangle { property color tint: Theme.emerald; property bool lit: true; width: 7; height: 7; radius: 4; color: lit ? tint : Theme.ov(0.15)
        Rectangle { anchors.centerIn: parent; width: 13; height: 13; radius: 7; color: Qt.rgba(parent.tint.r, parent.tint.g, parent.tint.b, 0.25); visible: parent.lit } }
    component ReadPill: Rectangle { property alias text: rpT.text; property color tint: Theme.amber; Layout.fillWidth: true; implicitHeight: 20; radius: 10; color: Qt.rgba(tint.r, tint.g, tint.b, 0.12); border.color: Qt.rgba(tint.r, tint.g, tint.b, 0.45)
        Text { id: rpT; anchors.centerIn: parent; color: parent.tint; font.family: Theme.mono; font.pixelSize: 9; font.bold: true } }

    property int sendView: 0    // 0 faders, 1 the 8 AUX sends of every strip, 2 the 8 FX sends (each a mini fader with PRE/POST), the way a desk flips to "sends on faders"
    property int sendsTick: 0   // bumped when sends change so the send rows re-read engine.send()
    // STRIP SECTIONS: what each strip shows (SETTINGS popover); off = a leaner strip. The fader, M/S, name and meters always stay.
    // EDIT LAYOUT: what the mixer shows and how wide a strip is. One JSON text in the settings; anything missing or odd in it falls back to the
    // layout the console ships with, so a damaged setting can never hide the faders (they are not in the list at all).
    property bool editing: false
    // 1.27 LAYERS (the bank column at the left) and the strip MOVE mode
    property string bankLayer: "ch1"
    property bool allCh: false
    property bool moving: false
    property int moveFrom: -1
    function pickLayer(l) {
        bankLayer = l; moving = false; moveFrom = -1
        if (l === "ch1" || l === "ch2" || l === "ch3") { allCh = false; sendView = 0; bank = l === "ch1" ? 0 : l === "ch2" ? 1 : 2 }
        else if (l === "allch" || l === "all") { sendView = 0; if (big) allCh = true; else { allCh = false; bank = 2 } if (l === "all") { monitorPanel = true; monitorAsked = true } }
        else if (l === "aux") { allCh = false; sendView = 1 }
        else if (l === "bus") go("bus"); else if (l === "main") go("routing"); else if (l === "dca") go("dca")
    }
    // MOVE: the first tap picks a strip, the second swaps it with the strip tapped (name, colour, fader, pan, mute, input)
    function moveTap(i) {
        if (moveFrom < 0) { moveFrom = i; return }
        const a = moveFrom, b = i; moveFrom = -1; if (a === b) return
        const sa = engine.stripLite(a), sb = engine.stripLite(b), ra = engine.inputRoutes[a], rb = engine.inputRoutes[b]
        engine.setName(a, sb.name); engine.setName(b, sa.name); engine.setColor(a, sb.color); engine.setColor(b, sa.color)
        engine.setGain(a, sb.db); engine.setGain(b, sa.db); engine.setPan(a, sb.pan); engine.setPan(b, sa.pan); engine.setMute(a, sb.mute); engine.setMute(b, sa.mute)
        if (ra !== undefined && rb !== undefined) { engine.setInputRoute(a, rb); engine.setInputRoute(b, ra) }
        const ic = Object.assign({}, lay.icons || {}), t = ic[a]; ic[a] = ic[b]; ic[b] = t; setLay("icons", ic)
    }
    // the strip's kind (an icon on its name plate): set by a click on the icon, else guessed from the name
    readonly property var kinds: ["mic", "inst", "fx", "phones", "card", "play", "radio", "talk", "plug"]
    readonly property var kindNames: ["MICROPHONE", "INSTRUMENT", "EFFECT / RETURN", "HEADPHONES / MONITOR", "DIGITAL AUDIO / PC", "MUSIC APP", "LIVE / STREAM", "VOICE / TALK", "LINE / SPARE"]
    function stripKind(i, name) { const ic = lay.icons || {}; if (ic[i] !== undefined && ic[i] !== null) return kinds[ic[i]]; const n = (name || "").toLowerCase()
        return /mic|vox|vocal|voice/.test(n) ? "mic" : /gtr|guitar|bass|key|piano|synth|inst|di\b/.test(n) ? "inst" : /fx|rev|delay|echo|ret/.test(n) ? "fx" : /iem|phone|mon|hp/.test(n) ? "phones"
            : /spotify|music|apple|tidal|deezer|youtube|yt|player|media/.test(n) ? "play" : /live|stream|tiktok|obs|radio/.test(n) ? "radio" : /talk|host|mc\b|speech/.test(n) ? "talk"
            : /digital|pc|usb|app|windows|desktop|system|game/.test(n) ? "card" : /reserve|spare|line|aux|in\b/.test(n) ? "plug" : "mic" }
    function setKind(i, k) { const ic = Object.assign({}, lay.icons || {}); if (k < 0) delete ic[i]; else ic[i] = k; setLay("icons", ic) }
    // CHANNEL ICON (1.27.3.18): a click on the strip's icon opens this selection (was: each click stepped to the next icon)
    Menu { id: kindMenu; property int strip: -1
        Repeater { model: page.kinds.length; delegate: MenuItem { text: i18n.t(page.kindNames[index], i18n.lang); onTriggered: page.setKind(kindMenu.strip, index) } }
        MenuSeparator {}
        MenuItem { text: i18n.t("AUTO (from the channel name)", i18n.lang); onTriggered: page.setKind(kindMenu.strip, -1) } }
    function cycleKind(i, name) { const ic = Object.assign({}, lay.icons || {}); ic[i] = (kinds.indexOf(stripKind(i, name)) + 1) % kinds.length; setLay("icons", ic) }
    readonly property var layDefault: ({ stripW: 124, rec: true, auto: true, fx: true, eq: true, phase: true, easy: true, masterVu: true, stack: true })
    readonly property var lay: { const d = Object.assign({}, layDefault); let o = {}; try { o = JSON.parse(settings.mixerLayout || "{}") || {} } catch (e) { o = {} }
        for (const k in d) { if (k === "stripW") { const w = Number(o.stripW); if (isFinite(w) && w >= 96 && w <= 180) d.stripW = Math.round(w) } else if (typeof o[k] === "boolean") d[k] = o[k] } return d }
    function setLay(k, v) { const o = Object.assign({}, lay); o[k] = v; settings.mixerLayout = JSON.stringify(o) }
    // STRIP ZOOM: wider or narrower channel strips (more or fewer channels on the screen): Ctrl+Shift + / - , or the − / + keys on the toolbar
    // FABFILTER QUICK-LOAD: the user's own installed Pro-Q (from the plug-in scan) into this channel's rack, its own editor opened; nothing is
    // bundled or downloaded. slot < 0: the first free slot. FabFilter and Pro-Q are trademarks of FabFilter; not affiliated.
    function addProQ(strip, slot) { const q = engine.proQ(); if (!q.found) { page.note = i18n.t("FabFilter Pro-Q not found — install it from fabfilter.com", i18n.lang); return }
        let k = slot; if (k < 0) k = engine.addToRack(strip, q.kind); else engine.setPlugin(strip, k, q.kind)
        if (k < 0) { page.note = i18n.t("The rack of this channel is full.", i18n.lang); return }
        engine.selectedStrip = strip; if (!engine.openPluginWindow(strip, k)) plugEd.openFor(strip, k, q.kind, q.name) }
    function stripZoom(d) { setLay("stripW", Math.max(96, Math.min(180, lay.stripW + d))) }
    Shortcut { sequences: ["Ctrl+Shift+=", "Ctrl+Shift++"]; enabled: page.visible; onActivated: page.stripZoom(8) }
    Shortcut { sequences: ["Ctrl+Shift+-", "Ctrl+Shift+_"]; enabled: page.visible; onActivated: page.stripZoom(-8) }
    property bool simple: settings.mixerSimple   // SIMPLE strips: the name, the tone knobs, pan, MUTE / SOLO and the fader; FULL adds every key and readout
    property bool showInput: true
    property bool showTone: true   // (a strip shorter than 820 px leaves it to the CHANNEL PANEL: the big VU needs the room) GAIN and the analog 3-band EQ on every strip (StripTone), as on the phones and browsers
    property bool showBadges: true
    property bool showPan: true
    property bool showGroups: true
    property bool showAi: true      // the AI chip: automix (gain sharing between open microphones) + the gain it applies right now
    Connections { target: engine; function onBusesChanged() { page.sendsTick++ } function onRoutingChanged() { page.sendsTick++ } function onStateChanged() { page.sendsTick++ } }
    property var selPlugins: engine.plugins(sel)
    property int stackTick: 0   // the racks changed: the STACK of every strip reads its four slots again
    Connections { target: engine; enabled: page.visible; function onStripsChanged() { page.selPlugins = engine.plugins(page.sel); page.stackTick++ } function onSelectedStripChanged() { page.selPlugins = engine.plugins(page.sel) } }
    property bool staleWhileHidden: false   // a strip changed while the page was hidden: re-read the sends and plugins once on re-open, not on every re-open
    Connections { target: engine; enabled: !page.visible; function onStripsChanged() { page.staleWhileHidden = true } function onSelectedStripChanged() { page.staleWhileHidden = true } }
    onVisibleChanged: {
        if (!visible) { live = false; return }
        liveT.restart()
        if (staleWhileHidden) { staleWhileHidden = false; page.selPlugins = engine.plugins(page.sel); page.sendsTick++ }   // shown again: what changed while hidden
    }
    // THE STRIP MENU (⋯ or right-click on a strip): ONE menu for every strip, built once in the background after the page opens (it was
    // built per strip on its first open: 150-300 ms in the click); opening it for a strip only sets which strip it acts on
    function openStripMenu(i, x, y, onto) { engine.selectedStrip = i; stripMenuL.asynchronous = false; stripMenuL.active = true; const m = stripMenuL.item; m.s = i; m.st = engine.stripLite(i); if (onto) m.popup(onto, x, y); else m.popup() }
    Timer { interval: 1500; running: page.visible && !stripMenuL.active; onTriggered: stripMenuL.active = true }
    Loader { id: stripMenuL; active: false; asynchronous: true; sourceComponent: Component {
    Menu { palette.window: Theme.cardSolid; palette.windowText: Theme.ink; palette.base: Theme.cardSolid; palette.text: Theme.ink; palette.button: Theme.cardRaised; palette.buttonText: Theme.ink; palette.highlight: Theme.accent; palette.highlightedText: "#000"; palette.light: Theme.cardRaised; palette.midlight: Theme.cardRaised; palette.mid: Theme.line; palette.dark: Theme.line; palette.disabled.windowText: Theme.dim; palette.disabled.text: Theme.dim;  id: more; width: 300; property int s: 0; property var st: null; function openFx() { fxMenu.open() } function closeFx() { fxMenu.close() } objectName: "stripMenu"
        MenuItem { text: i18n.t("Channel panel ›", i18n.lang); onTriggered: { page.sidePanel = true } }
        MenuItem { text: i18n.t("Plugin rack ›", i18n.lang); onTriggered: { engine.selectedStrip = more.s; page.rack = true } }
        MenuItem { text: i18n.t("Open EQ / tone", i18n.lang); onTriggered: page.go("dsp") }
        MenuItem { objectName: "stripProQ" + more.s; text: i18n.t("Add Pro-Q (your installed FabFilter plug-in)", i18n.lang); onTriggered: page.addProQ(more.s, -1) }
        MenuItem { enabled: false; text: i18n.t("FabFilter and Pro-Q are trademarks of FabFilter; not affiliated", i18n.lang) }
        MenuItem { text: i18n.t("Match the stereo partner (processing + rack)", i18n.lang); onTriggered: engine.matchStereoPair(more.s) }
        MenuItem { text: i18n.t("Open compressor", i18n.lang); onTriggered: page.go("dyn") }
        MenuItem { text: i18n.t("Open gate", i18n.lang); onTriggered: page.go("gate") }
        MenuItem { text: i18n.t("Sends to buses", i18n.lang); onTriggered: page.go("bus") }
        MenuSeparator {}
        MenuItem { text: i18n.t("Fader to 0 dB", i18n.lang); onTriggered: engine.setGain(more.s, 0) }
        MenuItem { text: i18n.t("Pan to centre", i18n.lang); onTriggered: engine.setPan(more.s, 0) }
        MenuItem { text: (more.st && more.st.autoPol ? "✓ " : "") + i18n.t("Phase: AUTO (turn round when out of phase with the mix)", i18n.lang); onTriggered: engine.setAutoPolarity(more.s, !(more.st && more.st.autoPol)) }
        MenuItem { text: (more.st && more.st.automix ? "✓ " : "") + i18n.t("AUTO MIX: this channel shares the gain with the others (AI MIX)", i18n.lang); onTriggered: engine.setAutomix(more.s, !(more.st && more.st.automix), more.st ? more.st.amWeight : 1) }
        Menu {   // ADD AN EFFECT: every built-in effect the LOCAL STORE has on, into this channel's rack, with its panel opened
            palette.window: Theme.cardSolid; palette.windowText: Theme.ink; palette.base: Theme.cardSolid; palette.text: Theme.ink; palette.button: Theme.cardRaised; palette.buttonText: Theme.ink; palette.highlight: Theme.accent; palette.highlightedText: "#000"; palette.light: Theme.cardRaised; palette.midlight: Theme.cardRaised; palette.mid: Theme.line; palette.dark: Theme.line; palette.disabled.windowText: Theme.dim; palette.disabled.text: Theme.dim; id: fxMenu; objectName: "stripFxMenu" + more.s; property int strip: more.s; title: i18n.t("Add an effect", i18n.lang)
            // by kind, six short lists (forty effects in one list run off the bottom of the screen); anything new lands in OTHER
            readonly property var groups: ({ "EQ / TONE": ["dyneq", "dualeq", "automiceq", "mseq", "isoeq", "wshape", "exciter", "subsynth"], "DYNAMICS": ["opto", "glue", "multiband", "maximizer", "transient", "deesser", "desquash", "peakremover", "barrier", "rider", "clean", "antifeedback", "dehiss"],
                "SATURATION / AMPS": ["analog", "drive", "tubeamp", "preamp", "postamp", "regulator", "protect", "tape", "convclip", "crusher"], "MODULATION": ["chorus", "flanger", "phaser", "tremolo", "wah", "mod", "autopan", "pitch", "doubler"],
                "SPACE / DELAY": ["reverb", "hall", "room", "delay", "syncdelay", "pingpong"], "SPATIAL / UTILITY": ["cinema", "iamfelement", "iamfrender", "imager", "dynwidener", "sampler"], "I/O FRAME": ["aec", "hybrid", "logic"] })
            function groupOf(kind) { const k = kind.replace("fx:", ""); for (const g in groups) if (groups[g].indexOf(k) >= 0) return g; return "OTHER" }
            Instantiator { model: { const all = engine.pluginCatalog().filter(x => x.fx), names = ["EQ / TONE", "DYNAMICS", "SATURATION / AMPS", "MODULATION", "SPACE / DELAY", "SPATIAL / UTILITY", "I/O FRAME", "OTHER"]; return names.filter(n => all.some(x => fxMenu.groupOf(x.kind) === n)) }
                delegate: Menu { palette.window: Theme.cardSolid; palette.windowText: Theme.ink; palette.base: Theme.cardSolid; palette.text: Theme.ink; palette.button: Theme.cardRaised; palette.buttonText: Theme.ink; palette.highlight: Theme.accent; palette.highlightedText: "#000"; palette.light: Theme.cardRaised; palette.midlight: Theme.cardRaised; palette.mid: Theme.line; palette.dark: Theme.line; palette.disabled.windowText: Theme.dim; palette.disabled.text: Theme.dim;  id: fxGroup; required property string modelData; title: i18n.t(modelData, i18n.lang)
                    property bool wanted: false; onAboutToShow: wanted = true   // BUILT WHEN FIRST OPENED: the effect and sample lists are made when their sub-menu opens, not with the strip menu (300 ms a strip)
                    Instantiator { active: fxGroup.wanted; model: engine.pluginCatalog().filter(x => x.fx && fxMenu.groupOf(x.kind) === fxGroup.modelData)
                        delegate: MenuItem { required property var modelData; text: i18n.t(modelData.name ?? "", i18n.lang)
                            onTriggered: { const k = engine.addToRack(fxMenu.strip, modelData.kind); if (k >= 0) plugEd.openFor(fxMenu.strip, k, modelData.kind, modelData.name); else page.note = i18n.t("The rack of this channel is full.", i18n.lang) } }
                        onObjectAdded: function (i, o) { fxGroup.insertItem(i, o) } onObjectRemoved: function (i, o) { fxGroup.removeItem(o) } } }
                onObjectAdded: function (i, o) { fxMenu.insertMenu(i, o) } onObjectRemoved: function (i, o) { fxMenu.removeMenu(o) } } }
        Menu {   // PLAY A SAMPLE: the 100 built-in samples by category; the pick plays in this channel through its SAMPLE PLAYER
            palette.window: Theme.cardSolid; palette.windowText: Theme.ink; palette.base: Theme.cardSolid; palette.text: Theme.ink; palette.button: Theme.cardRaised; palette.buttonText: Theme.ink; palette.highlight: Theme.accent; palette.highlightedText: "#000"; palette.light: Theme.cardRaised; palette.midlight: Theme.cardRaised; palette.mid: Theme.line; palette.dark: Theme.line; palette.disabled.windowText: Theme.dim; palette.disabled.text: Theme.dim; id: smpMenu; property int strip: more.s; title: i18n.t("Play a sample", i18n.lang)
            Instantiator { model: samples.categories
                delegate: Menu { palette.window: Theme.cardSolid; palette.windowText: Theme.ink; palette.base: Theme.cardSolid; palette.text: Theme.ink; palette.button: Theme.cardRaised; palette.buttonText: Theme.ink; palette.highlight: Theme.accent; palette.highlightedText: "#000"; palette.light: Theme.cardRaised; palette.midlight: Theme.cardRaised; palette.mid: Theme.line; palette.dark: Theme.line; palette.disabled.windowText: Theme.dim; palette.disabled.text: Theme.dim;  id: catMenu; required property string modelData; title: modelData
                    property bool wanted: false; onAboutToShow: wanted = true
                    Instantiator { active: catMenu.wanted; model: samples.list.filter(x => x.category === catMenu.modelData)
                        delegate: MenuItem { required property var modelData; text: modelData.id + "  " + i18n.t(modelData.name ?? "", i18n.lang)
                            onTriggered: { if (engine.playSampleOnStrip(smpMenu.strip, modelData.id) < 0) page.note = i18n.t("The rack of this channel is full.", i18n.lang) } }
                        onObjectAdded: function (i, o) { catMenu.insertItem(i, o) } onObjectRemoved: function (i, o) { catMenu.removeItem(o) } } }
                onObjectAdded: function (i, o) { smpMenu.insertMenu(i, o) } onObjectRemoved: function (i, o) { smpMenu.removeMenu(o) } } }
        MenuItem { text: i18n.t("Sample player (play a sample in this channel)", i18n.lang); onTriggered: { const k = engine.addToRack(more.s, "fx:sampler"); if (k >= 0) plugEd.openFor(more.s, k, "fx:sampler", "SAMPLE PLAYER"); else page.note = i18n.t("The rack of this channel is full.", i18n.lang) } }
        MenuItem { text: i18n.t("De-squash (give back what a heavy compressor took)", i18n.lang); onTriggered: { const k = engine.addToRack(more.s, "fx:desquash"); if (k >= 0) plugEd.openFor(more.s, k, "fx:desquash", "DE-SQUASH"); else page.note = i18n.t("The rack of this channel is full.", i18n.lang) } }
        MenuItem { text: i18n.t("Pre amp (the first gain stage)", i18n.lang); onTriggered: { const k = engine.addToRack(more.s, "fx:preamp"); if (k >= 0) plugEd.openFor(more.s, k, "fx:preamp", "PRE AMP"); else page.note = i18n.t("The rack of this channel is full.", i18n.lang) } }
        MenuItem { text: i18n.t("Post amp (level, tilt and soft clip at the end)", i18n.lang); onTriggered: { const k = engine.addToRack(more.s, "fx:postamp"); if (k >= 0) plugEd.openFor(more.s, k, "fx:postamp", "POST AMP"); else page.note = i18n.t("The rack of this channel is full.", i18n.lang) } }
        MenuItem { text: i18n.t("Power regulator (holds the level steady)", i18n.lang); onTriggered: { const k = engine.addToRack(more.s, "fx:regulator"); if (k >= 0) plugEd.openFor(more.s, k, "fx:regulator", "POWER REGULATOR"); else page.note = i18n.t("The rack of this channel is full.", i18n.lang) } }
        MenuItem { text: i18n.t("Short protect (cuts the output on a fault)", i18n.lang); onTriggered: { const k = engine.addToRack(more.s, "fx:protect"); if (k >= 0) plugEd.openFor(more.s, k, "fx:protect", "SHORT PROTECT"); else page.note = i18n.t("The rack of this channel is full.", i18n.lang) } }
        MenuItem { text: i18n.t("Voice rider (keeps a voice at one level)", i18n.lang); onTriggered: { const k = engine.addToRack(more.s, "fx:rider"); if (k >= 0) plugEd.openFor(more.s, k, "fx:rider", "VOICE RIDER"); else page.note = i18n.t("The rack of this channel is full.", i18n.lang) } }
        MenuItem { text: i18n.t("Voice clean (less noise and room, no delay)", i18n.lang); onTriggered: { const k = engine.addToRack(more.s, "fx:clean"); if (k >= 0) plugEd.openFor(more.s, k, "fx:clean", "VOICE CLEAN"); else page.note = i18n.t("The rack of this channel is full.", i18n.lang) } }
        MenuItem { text: i18n.t("Flatten DSP (EQ, dyn, delay, Ø)", i18n.lang); onTriggered: engine.resetStripDsp(more.s) }
        MenuItem { text: i18n.t("Reset channel (keep name, colour)", i18n.lang); onTriggered: engine.resetStrip(more.s) }
        MenuSeparator {}
        MenuItem { text: i18n.t("Copy channel", i18n.lang); onTriggered: engine.copyChannel(more.s) }
        MenuItem { text: i18n.t("Paste channel (DSP, sends, pan)", i18n.lang); enabled: engine.channelClipboard; onTriggered: engine.pasteChannel(more.s) }
        MenuSeparator {}
        MenuItem { text: (engine.recallSafe(more.s) ? "✓ " : "") + i18n.t("Recall safe (scenes skip it)", i18n.lang); onTriggered: engine.setRecallSafe(more.s, !engine.recallSafe(more.s)) }
        MenuItem { text: i18n.t("DCA group…", i18n.lang) + (more.st && more.st.dca > 0 ? "  (" + more.st.dca + ")" : ""); onTriggered: dcaPanels.openAssign(more.st && more.st.dca > 0 ? more.st.dca : 1, more.s) }
        MenuItem { text: i18n.t("Listen here: monitor = master", i18n.lang); onTriggered: engine.setMonitor(0, page.mon.db, page.mon.dim, page.mon.mono, page.mon.mute) }
        MenuItem { text: (more.st && more.st.armed ? "✓ " : "") + i18n.t("Arm for recording (pre-fader WAV)", i18n.lang); onTriggered: engine.setArmed(more.s, !(more.st && more.st.armed)) }
    } } }
    // keyboard: ← → select strip, M mute, S solo, 0 fader to 0 dB, Ctrl+Z / Ctrl+Y undo / redo, A A/B, R plugin rack, Esc clear solo
    focus: true
    Keys.onPressed: function (e) {
        if (e.key === Qt.Key_Left) { engine.selectedStrip = Math.max(0, page.sel - 1); e.accepted = true }
        else if (e.key === Qt.Key_Right) { engine.selectedStrip = Math.min(engine.strips - 1, page.sel + 1); e.accepted = true }
        else if (e.key === Qt.Key_M) engine.setMute(page.sel, !(page.selSt && page.selSt.mute))
        else if (e.key === Qt.Key_S && !(e.modifiers & Qt.ControlModifier)) engine.setSolo(page.sel, !(page.selSt && page.selSt.solo))
        else if (e.key === Qt.Key_0) engine.setGain(page.sel, 0)
        else if (e.key === Qt.Key_Z && (e.modifiers & Qt.ControlModifier)) engine.undo()
        else if (e.key === Qt.Key_Y && (e.modifiers & Qt.ControlModifier)) engine.redo()
        else if (e.key === Qt.Key_A) engine.toggleAB()
        else if (e.key === Qt.Key_R) page.rack = !page.rack
        else if (e.key === Qt.Key_Escape) engine.clearSolo()
    }
    readonly property var mon: engine.monitor
    property bool stripMenuDemo: false   // the screenshots: opens strip 1's menu with ADD AN EFFECT
    property string note: ""   // a short line in the ACTIONS bar (the rack is full ...)
    Timer { running: page.note !== ""; interval: 5000; onTriggered: page.note = "" }
    signal go(string id)
    readonly property int sel: engine.selectedStrip
    // the selected strip's state, read again only when THAT strip changed (its version): a fader moved on another strip no longer re-runs
    // every binding of the channel panel (~3 ms per fader step)
    // HIDDEN (another page shown; the mixer stays built): the strip tick is held, so fader moves from a remote, MIDI or a scene run none of
    // this page's bindings; shown again, it takes the engine's tick and every strip reads afresh
    property int sTick: 0
    Binding on sTick { when: page.visible; value: engine.stripTick; restoreMode: Binding.RestoreNone }
    readonly property int selVer: engine.stripVer(sel, page.sTick)
    readonly property var selSt: engine.stripAt(sel, selVer)
    readonly property var selCh: engine.channelParams(sel)
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 8
        Rectangle {
            Layout.fillWidth: true; implicitHeight: barFlow.implicitHeight + 14; radius: 8; color: Theme.card; border.color: Theme.line
            // a Flow, not a RowLayout: in a narrow window (or with large Windows scaling) the chips wrap onto a second line instead of
            // being squeezed below their text, which drew the labels over each other
            Flow {
                id: barFlow; anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; anchors.leftMargin: 10; anchors.rightMargin: 10; spacing: 6
                Text { text: i18n.t("PAGES:", i18n.lang); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; font.letterSpacing: 2 }
                BankBar { visible: page.big; objectName: "mixerBankBar"; bank: page.bank; prefix: "CH"; accent: true; onPicked: b => page.bank = b }
                Repeater {
                    model: page.big ? [] : ["PAGE 1: CH 01-16", "PAGE 2: CH 17-32", "ALL 32 CH"]
                    delegate: Rectangle {
                        implicitWidth: lbl.implicitWidth + 16; implicitHeight: 20; radius: 7
                        color: page.bank === index ? Theme.amber : Theme.ov(0.06)
                        gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(page.bank === index ? Theme.amber : Theme.ov(0.06)) } GradientStop { position: 1; color: Theme.btnBottom(page.bank === index ? Theme.amber : Theme.ov(0.06)) } }
                        Text { id: lbl; anchors.centerIn: parent; text: modelData; color: page.bank === index ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                        MouseArea { anchors.fill: parent; onClicked: page.bank = index }
                    }
                }
                Rectangle { implicitWidth: 1; implicitHeight: 16; color: Theme.lineSoft }
                Rectangle { objectName: "editLayoutKey"; implicitWidth: elT.implicitWidth + 16; implicitHeight: 20; radius: 7; color: page.editing ? Theme.cyan : Theme.ov(0.06); border.color: page.editing ? Theme.cyan : Theme.lineSoft
                    Text { id: elT; anchors.centerIn: parent; text: page.editing ? i18n.t("DONE", i18n.lang) : i18n.t("EDIT LAYOUT", i18n.lang); color: page.editing ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: page.editing = !page.editing } }
                Repeater {   // SIMPLE: only what a first mix needs on each strip; FULL: every key and readout
                    model: [[true, "SIMPLE"], [false, "FULL"]]
                    delegate: Rectangle { objectName: "mixerView_" + modelData[1]; readonly property bool on: page.simple === modelData[0]
                        implicitWidth: vwT.implicitWidth + 16; implicitHeight: 20; radius: 7; color: on ? Theme.amber : Theme.ov(0.06); border.color: on ? Theme.amber : Theme.lineSoft
                        Text { id: vwT; anchors.centerIn: parent; text: i18n.t(modelData[1], i18n.lang); color: parent.on ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { page.simple = modelData[0]; settings.mixerSimple = modelData[0] } } } }
                Rectangle { implicitWidth: 1; implicitHeight: 16; color: Theme.lineSoft }
                Repeater {
                    model: ["FADERS", "AUX SENDS", "FX SENDS"]
                    delegate: Rectangle {
                        implicitWidth: svl.implicitWidth + 14; implicitHeight: 20; radius: 7
                        color: page.sendView === index ? (index === 0 ? Theme.cyan : index === 1 ? Theme.emerald : "#a78bfa") : Theme.ov(0.06)
                        gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(page.sendView === index ? (index === 0 ? Theme.cyan : index === 1 ? Theme.emerald : "#a78bfa") : Theme.ov(0.06)) } GradientStop { position: 1; color: Theme.btnBottom(page.sendView === index ? (index === 0 ? Theme.cyan : index === 1 ? Theme.emerald : "#a78bfa") : Theme.ov(0.06)) } }
                        Text { id: svl; anchors.centerIn: parent; text: modelData; color: page.sendView === index ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                        MouseArea { anchors.fill: parent; onClicked: page.sendView = index }
                        ToolTip.visible: svh.hovered; ToolTip.text: index === 0 ? i18n.t("Channel faders", i18n.lang) : index === 1 ? i18n.t("Sends to AUX 1-8 on the strips (monitor mixes)", i18n.lang) : i18n.t("Sends to FX 1-8 on the strips (reverb, delay...)", i18n.lang); HoverHandler { id: svh }
                    }
                }
                Rectangle { implicitWidth: 1; implicitHeight: 16; color: Theme.lineSoft }
                Rectangle { id: gb82; implicitWidth: Math.max(90, children[0].implicitWidth + 12); implicitHeight: 20; radius: 7; color: page.sidePanel ? Qt.rgba(0.235, 0.784, 0.859, 0.18) : Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb82.color) } GradientStop { position: 1; color: Theme.btnBottom(gb82.color) } } border.color: page.sidePanel ? Theme.cyan : "transparent"; Text { anchors.centerIn: parent; text: i18n.t("CHANNEL PANEL", i18n.lang); color: page.sidePanel ? Theme.cyan : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: page.sidePanel = !page.sidePanel } }
                Rectangle { id: gb83; implicitWidth: Math.max(70, children[0].implicitWidth + 14); implicitHeight: 20; radius: 7; color: page.vuMode ? Qt.rgba(0.984, 0.749, 0.141, 0.2) : Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb83.color) } GradientStop { position: 1; color: Theme.btnBottom(gb83.color) } } border.color: page.vuMode ? Theme.amber : "transparent"; Text { anchors.centerIn: parent; text: page.vuMode ? i18n.t("VU: ANALOG", i18n.lang) : i18n.t("VU: DIGITAL", i18n.lang); color: page.vuMode ? Theme.amber : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: settings.vuStyle = page.vuMode ? "digital" : "analog" } }
                // AUTO INPUT: one switch. ON: the input opens by itself (the microphone, or COMPUTER SOUND where no microphone can be opened);
                // OFF: no input at all, nothing is captured (also on the phones' service). One program's sound: APP SOUND next to it
                Rectangle { id: autoInBtn; objectName: "autoInput"; readonly property bool on: engine.autoInputOn
                    implicitWidth: autoInTxt.implicitWidth + 16; implicitHeight: 20; radius: 7; color: on ? Qt.rgba(0.133, 0.827, 0.933, 0.2) : Theme.ov(0.06)
                    gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(autoInBtn.color) } GradientStop { position: 1; color: Theme.btnBottom(autoInBtn.color) } } border.color: on ? Theme.cyan : "transparent"
                    Text { id: autoInTxt; anchors.centerIn: parent; color: autoInBtn.on ? Theme.cyan : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true
                        text: (autoInBtn.on ? i18n.t("AUTO INPUT: ON", i18n.lang) : i18n.t("AUTO INPUT: OFF", i18n.lang))
                              + (engine.inputSource === "mic" ? " · " + i18n.t("MIC", i18n.lang) : engine.inputSource === "music" ? " · " + i18n.t("COMPUTER SOUND", i18n.lang) : engine.inputSource === "app" ? " · " + engine.appSourceName() : engine.running ? " · " + i18n.t("NO INPUT", i18n.lang) : "") }
                    MouseArea { anchors.fill: parent; hoverEnabled: true
                        ToolTip.visible: containsMouse; ToolTip.delay: 500
                        ToolTip.text: i18n.t("ON: the input opens by itself when the sound starts: the microphone, or the computer's sound where no microphone can be opened. OFF: no input is opened and nothing is captured, here and on the phones' service.", i18n.lang)
                        onClicked: { const m = engine.setAutoInput(!autoInBtn.on); if (m && m.backend) settings.rememberDevice(m.backend, m.in, m.out, m.rate, m.frames, m.inChannels, m.outChannels) } } }
                // APP CONTROLS (1.27.3.16): every program on its own channels (Spotify, Apple Music, YouTube / YT Music, TIDAL ...): its name,
                // the channels, and ⏮ ⏯ ⏭ sent to that program's window only (Windows' own media commands; nothing inside the program is read)
                Repeater { model: typeof apps !== "undefined" ? apps.captures.filter(c => !c.device && !c.test) : []
                    delegate: Rectangle { objectName: "appCtl_" + modelData.slot; implicitWidth: appCtlRow.implicitWidth + 12; implicitHeight: 22; radius: 7; color: Theme.ov(0.06); border.color: Theme.emerald
                        RowLayout { id: appCtlRow; anchors.centerIn: parent; spacing: 4
                            Text { text: (modelData.name || "").replace(/\.exe$/i, "").toUpperCase().slice(0, 12) + (modelData.strips && modelData.strips.length ? " · CH " + modelData.strips.map(s => s + 1).join("-") : ""); color: Theme.emerald; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                            Repeater { model: [["⏮", "prev"], ["⏯", "play"], ["⏭", "next"]]
                                delegate: Text { text: modelData[0]; color: Theme.ink; font.pixelSize: 12; objectName: "appCtlKey_" + modelData[1]
                                    MouseArea { anchors.fill: parent; anchors.margins: -4; onClicked: apps.mediaKey(appCtlRow.parent.slotNo, modelData[1]) } } } }
                        readonly property int slotNo: modelData.slot } }
                // APP SOUND: ONE program (Spotify, TIDAL, Deezer, Roon, a browser playing YouTube ...) as CH 1-2, nothing else from the computer
                Rectangle { id: appBtn; objectName: "inputSource_app"; readonly property bool on: engine.inputSource === "app" || engine.inputSource === "music"
                    implicitWidth: appTxt.implicitWidth + 16; implicitHeight: 20; radius: 7; color: on ? Qt.rgba(0.133, 0.827, 0.933, 0.2) : Theme.ov(0.06)
                    gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(appBtn.color) } GradientStop { position: 1; color: Theme.btnBottom(appBtn.color) } } border.color: on ? Theme.cyan : "transparent"
                    opacity: engine.computerSoundAvailable ? 1 : 0.45
                    Text { id: appTxt; anchors.centerIn: parent; text: i18n.t("INPUT: APP SOUND", i18n.lang) + (engine.inputSource === "music" ? " · " + i18n.t("COMPUTER SOUND", i18n.lang) : engine.inputSource === "app" ? " · " + engine.appSourceName() : "") + " ▾"; color: appBtn.on ? Theme.cyan : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    MouseArea { anchors.fill: parent; hoverEnabled: true
                        ToolTip.visible: containsMouse; ToolTip.delay: 500
                        ToolTip.text: i18n.t("The sound of one program only (Spotify, TIDAL, Deezer, Roon, a browser playing YouTube) becomes the input on CH 1-2. It is the sound Windows plays: nothing is downloaded or copied. Needs Windows 10 version 2004 or later.", i18n.lang)
                        onClicked: { appPop.apps = engine.appSources(); appPop.open() } }
                    Popup { id: appPop; objectName: "appSoundPop"; margins: 8; property var apps: []; y: parent.height + 4; width: 330; padding: 10; focus: true; closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                        background: Rectangle { color: Theme.card; border.color: Theme.line; radius: 8 }
                        Column { width: parent.width; spacing: 4
                            Text { width: parent.width; text: i18n.t("APP SOUND: pick the program to hear on CH 1-2", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; wrapMode: Text.Wrap }
                            Text { width: parent.width; visible: appPop.apps.length === 0; text: engine.computerSoundAvailable ? i18n.t("No program is playing sound right now. Start the music in Spotify, TIDAL, Deezer, Roon or a browser, then open this list again.", i18n.lang) : i18n.t("APP SOUND needs Windows 10 version 2004 or later.", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8; wrapMode: Text.Wrap }
                            Rectangle { width: parent.width; height: 24; radius: 5; visible: engine.computerSoundAvailable; color: engine.inputSource === "music" ? Qt.rgba(0.133, 0.827, 0.933, 0.2) : (allMa.containsMouse ? Theme.ov(0.08) : "transparent")
                                Text { anchors.verticalCenter: parent.verticalCenter; x: 8; width: parent.width - 16; elide: Text.ElideRight; text: i18n.t("Every app (COMPUTER SOUND)", i18n.lang); color: engine.inputSource === "music" ? Theme.cyan : Theme.ink; font.family: Theme.mono; font.pixelSize: 9 }
                                MouseArea { id: allMa; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                    onClicked: { appPop.close(); const m = engine.setInputSource("music"); if (m && m.backend) settings.rememberDevice(m.backend, m.in, m.out, m.rate, m.frames, m.inChannels, m.outChannels) } } }
                            Repeater { model: appPop.apps
                                delegate: Rectangle { id: appRow; width: parent.width; height: 24; radius: 5; color: modelData.current ? Qt.rgba(0.133, 0.827, 0.933, 0.2) : (rowMa.containsMouse ? Theme.ov(0.08) : "transparent")
                                    Text { anchors.verticalCenter: parent.verticalCenter; x: 8; width: parent.width - 16; elide: Text.ElideRight; text: modelData.name; color: modelData.current ? Theme.cyan : Theme.ink; font.family: Theme.mono; font.pixelSize: 9 }
                                    MouseArea { id: rowMa; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                        onClicked: { appPop.close(); const m = engine.setInputSource(modelData.id); if (m && m.backend) settings.rememberDevice(m.backend, m.in, m.out, m.rate, m.frames, m.inChannels, m.outChannels) } } } }
                            Text { width: parent.width; text: i18n.t("A service that protects its stream (DRM) may come through silent: Windows does not hand its sound to other programs, and AmF X1 does not work around that.", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7; wrapMode: Text.Wrap } } } }
                Rectangle { id: gb84; visible: page.vuMode; implicitWidth: Math.max(86, children[0].implicitWidth + 14); implicitHeight: 20; radius: 7; color: Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb84.color) } GradientStop { position: 1; color: Theme.btnBottom(gb84.color) } } Text { anchors.centerIn: parent; text: i18n.t("0 VU = ", i18n.lang) + engine.vuRefDb + i18n.t(" dBFS", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8 } MouseArea { anchors.fill: parent; onClicked: engine.vuRefDb = engine.vuRefDb === -18 ? -20 : engine.vuRefDb === -20 ? -14 : -18 } }
                Rectangle { id: gb85; implicitWidth: Math.max(64, children[0].implicitWidth + 12); implicitHeight: 20; radius: 7; color: page.monitorShown ? Qt.rgba(0.2, 0.9, 0.5, 0.18) : Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb85.color) } GradientStop { position: 1; color: Theme.btnBottom(gb85.color) } } border.color: page.monitorShown ? Theme.emerald : "transparent"; Text { anchors.centerIn: parent; text: i18n.t("MONITOR", i18n.lang); color: page.monitorShown ? Theme.emerald : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: { if (page.monitorFits) page.monitorPanel = !page.monitorPanel; else { page.monitorAsked = !page.monitorShown; if (page.monitorAsked) page.monitorPanel = true } } } }
                // LIVE SYNC: with the phone remote on, how many phones / browsers follow this mixer (a fader they move lights up cyan here)
                Rectangle { id: syncChip; objectName: "liveSyncChip"; visible: remote.running; implicitWidth: syncT.implicitWidth + 18; implicitHeight: 20; radius: 10
                    color: remote.remotes > 0 ? Qt.rgba(0.133, 0.827, 0.933, 0.16) : Qt.rgba(0.984, 0.749, 0.141, 0.14); border.color: remote.remotes > 0 ? Theme.cyan : Theme.amber
                    Row { anchors.centerIn: parent; spacing: 5
                        Rectangle { width: 7; height: 7; radius: 4; anchors.verticalCenter: parent.verticalCenter; color: remote.remotes > 0 ? Theme.cyan : Theme.amber
                            SequentialAnimation on opacity { running: remote.remotes > 0 && engine.uiAwake; loops: Animation.Infinite; NumberAnimation { to: 0.35; duration: 700 } NumberAnimation { to: 1; duration: 700 } } }
                        Text { id: syncT; text: "⇄ " + i18n.t("LIVE SYNC", i18n.lang) + " · " + (remote.remotes > 0 ? remote.remotes + " " + i18n.t("CONNECTED", i18n.lang) : i18n.t("waiting for a phone or browser", i18n.lang))
                            color: remote.remotes > 0 ? Theme.cyan : Theme.amber; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } }
                    HoverHandler { id: syncH } ToolTip.visible: syncH.hovered; ToolTip.delay: 400
                    ToolTip.text: i18n.t("Faders, mutes, solos and names follow the phones and browsers connected to this console, and every move here reaches them at once. A fader moved from a phone lights up here.", i18n.lang) }
                DspModeSwitch { objectName: "mixerDspMode" }   // DIGITAL / ANALOG for the master and every channel, right on the mixer
                Text { width: Math.min(implicitWidth, 340); height: 20; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight   // the engine's status, at most 340 px (the full text is on STATUS)
                    text: engine.running ? engine.status : i18n.t("ENGINE IDLE: connect a sound card", i18n.lang); color: engine.running ? Theme.emerald : Theme.amber; font.family: Theme.mono; font.pixelSize: 8 }
                // SETTINGS: a quick popover with the mixer's own options, and a link to the full SETTINGS page
                Rectangle { id: gear; implicitWidth: gearT.implicitWidth + 16; implicitHeight: 20; radius: 7; color: quick.visible ? Theme.amber : Theme.ov(0.08); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gear.color) } GradientStop { position: 1; color: Theme.btnBottom(gear.color) } } border.color: Theme.lineSoft
                    Text { id: gearT; anchors.centerIn: parent; text: i18n.t("⚙ SETTINGS", i18n.lang); color: quick.visible ? "#000" : Theme.ink; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    MouseArea { anchors.fill: parent; onClicked: quick.visible ? quick.close() : quick.open() }
                    ToolTip.visible: gearHov.hovered && !quick.visible; ToolTip.text: i18n.t("Mixer settings", i18n.lang); HoverHandler { id: gearHov }
                    Popup { id: quick; objectName: "mixerQuick"; x: parent.width - width; y: parent.height + 6; width: 300; padding: 10; modal: false; focus: true; closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                        background: Rectangle { radius: 8; color: Theme.cardRaised; border.color: Theme.amber }
                        contentItem: ColumnLayout { spacing: 6
                            Text { text: i18n.t("MIXER SETTINGS", i18n.lang); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; font.letterSpacing: 2 }
                            Text { text: i18n.t("What you change here is saved as the default for next time.", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                            Repeater { model: [
                                    { t: "Strip: GAIN + 3-band EQ", k: "sTone" }, { t: "VU faces instead of bars", k: "vu" }, { t: "Monitor (control room) panel", k: "monitor" }, { t: "Plugin rack", k: "rack" }, { t: "Channel panel", k: "channel" }, { t: "Confirm reset / flatten", k: "confirm" }, { t: "Tooltips", k: "tips" }, { t: "Strip: INPUT chip", k: "sInput" }, { t: "Strip: DSP badges", k: "sBadges" }, { t: "Strip: pan", k: "sPan" }, { t: "Strip: AI chip", k: "sAi" }, { t: "Strip: groups / sends readout", k: "sGroups" } ]
                                delegate: RowLayout { Layout.fillWidth: true
                                    readonly property bool on: modelData.k === "sTone" ? page.showTone : modelData.k === "vu" ? page.vuMode : modelData.k === "monitor" ? page.monitorPanel : modelData.k === "rack" ? page.rack : modelData.k === "channel" ? page.sidePanel : modelData.k === "confirm" ? settings.confirmDestructive : modelData.k === "sInput" ? page.showInput : modelData.k === "sBadges" ? page.showBadges : modelData.k === "sPan" ? page.showPan : modelData.k === "sAi" ? page.showAi : modelData.k === "sGroups" ? page.showGroups : settings.tooltips
                                    Text { text: i18n.t(modelData.t ?? "", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; Layout.fillWidth: true }
                                    Rectangle { implicitWidth: 40; implicitHeight: 18; radius: 9; color: on ? Theme.emerald : Theme.ov(0.1); Rectangle { width: 14; height: 14; radius: 7; y: 2; x: on ? 24 : 2; color: on ? "#000" : Theme.muted }
                                        MouseArea { anchors.fill: parent; onClicked: {
                                            var v = !on
                                            if (modelData.k === "sTone") page.showTone = v; else if (modelData.k === "vu") { settings.vuStyle = v ? "analog" : "digital" } else if (modelData.k === "monitor") { page.monitorPanel = v; settings.monitorPanelDefault = v } else if (modelData.k === "rack") { page.rack = v; settings.rackDefault = v }
                                            else if (modelData.k === "channel") { page.sidePanel = v; settings.channelPanelDefault = v } else if (modelData.k === "confirm") settings.confirmDestructive = v; else if (modelData.k === "sInput") page.showInput = v; else if (modelData.k === "sBadges") page.showBadges = v; else if (modelData.k === "sPan") page.showPan = v; else if (modelData.k === "sAi") page.showAi = v; else if (modelData.k === "sGroups") page.showGroups = v; else settings.tooltips = v } } } } }
                            RowLayout { Layout.fillWidth: true
                                Text { text: i18n.t("0 VU =", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 }
                                Repeater { model: [-18, -20, -14]; delegate: Rectangle { id: gb86; implicitWidth: 34; implicitHeight: 18; radius: 7; color: engine.vuRefDb === modelData ? Theme.amber : Theme.ov(0.08); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb86.color) } GradientStop { position: 1; color: Theme.btnBottom(gb86.color) } } Text { anchors.centerIn: parent; text: modelData; color: engine.vuRefDb === modelData ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: engine.vuRefDb = modelData } } }
                                Text { text: i18n.t("dBFS", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 } Item { Layout.fillWidth: true } }
                            RowLayout { Layout.fillWidth: true
                                Text { text: i18n.t("Clip point", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 }
                                MSlider { Layout.fillWidth: true; from: -12; to: 0; stepSize: 0.1; value: settings.clipDb; onMoved: settings.clipDb = value }
                                Text { text: settings.clipDb.toFixed(1) + i18n.t(" dBFS", i18n.lang); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 8 } }
                            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.lineSoft }
                            Rectangle { id: gb87; Layout.fillWidth: true; implicitHeight: 24; radius: 7; color: Qt.rgba(0.235, 0.784, 0.859, 0.18); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb87.color) } GradientStop { position: 1; color: Theme.btnBottom(gb87.color) } } border.color: Theme.cyan; Text { anchors.centerIn: parent; text: i18n.t("ALL SETTINGS ›", i18n.lang); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: { quick.close(); page.go("sys") } } }
                        } } }
            }
        }
        // the action bar: global mixer actions, four quick scenes, and the 10 PLUGIN slots of the selected channel
        Rectangle {
            Layout.fillWidth: true; implicitHeight: 34; radius: 8; color: Theme.card; border.color: Theme.line
            // more buttons to the right: a fade and a "›" say so (the bar scrolls sideways; a cut button looked like a bug)
            Rectangle { z: 5; visible: !actFlick.atXEnd; anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 1; width: 34; radius: 8
                gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "transparent" } GradientStop { position: 0.6; color: Theme.card } }
                Text { anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter; text: "›"; color: Theme.orange; font.pixelSize: 16; font.bold: true }
                MouseArea { objectName: "scrollHintArea"; anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: actFlick.contentX = Math.max(0, actFlick.contentWidth - actFlick.width) } }
            Flickable {   // the action bar scrolls sideways when a language makes it wider than the window (nothing is cut off)
                id: actFlick; anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10; clip: true; contentWidth: bar.implicitWidth; contentHeight: height; flickableDirection: Flickable.HorizontalFlick; boundsBehavior: Flickable.StopAtBounds; interactive: contentWidth > width
            RowLayout {
                height: parent.height; width: Math.max(implicitWidth, parent.width); spacing: 5
                property bool anyMute: engine.anyMute
                property bool anySolo: engine.anySolo
                id: bar
                Text { text: i18n.t("ACTIONS:", i18n.lang); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; font.letterSpacing: 2 }
                Text { visible: page.note !== ""; text: page.note; color: Theme.amber; font.pixelSize: 9 }
                Rectangle { id: gb88; implicitWidth: Math.max(44, children[0].implicitWidth + 12); implicitHeight: 20; radius: 7; color: engine.canUndo ? Theme.ov(0.1) : Theme.ov(0.03); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb88.color) } GradientStop { position: 1; color: Theme.btnBottom(gb88.color) } } Text { anchors.centerIn: parent; text: i18n.t("↶ UNDO", i18n.lang); color: engine.canUndo ? Theme.ink : Theme.dim; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } MouseArea { anchors.fill: parent; enabled: engine.canUndo; onClicked: engine.undo() } }
                Rectangle { id: gb89; implicitWidth: Math.max(44, children[0].implicitWidth + 12); implicitHeight: 20; radius: 7; color: engine.canRedo ? Theme.ov(0.1) : Theme.ov(0.03); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb89.color) } GradientStop { position: 1; color: Theme.btnBottom(gb89.color) } } Text { anchors.centerIn: parent; text: i18n.t("REDO ↷", i18n.lang); color: engine.canRedo ? Theme.ink : Theme.dim; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } MouseArea { anchors.fill: parent; enabled: engine.canRedo; onClicked: engine.redo() } }
                Rectangle { id: gb90; implicitWidth: 44; implicitHeight: 20; radius: 7; color: engine.abSlot === "B" ? Theme.pink : Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb90.color) } GradientStop { position: 1; color: Theme.btnBottom(gb90.color) } } border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: "A / B: " + engine.abSlot; color: engine.abSlot === "B" ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } MouseArea { anchors.fill: parent; onClicked: engine.toggleAB() } ToolTip.visible: abHov.hovered; ToolTip.text: i18n.t("Compare two console states: the first press keeps the current console as B and shows A; press again to swap", i18n.lang); HoverHandler { id: abHov } }
                Rectangle { width: 1; implicitHeight: 20; color: Theme.lineSoft }
                Rectangle { id: gb91; objectName: "muteAllBtn"; implicitWidth: 72; implicitHeight: 20; radius: 7; color: engine.allMuted ? Theme.danger : Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb91.color) } GradientStop { position: 1; color: Theme.btnBottom(gb91.color) } } border.width: 1; border.color: bar.anyMute ? Theme.danger : "transparent"; Text { anchors.centerIn: parent; text: engine.allMuted ? i18n.t("UNMUTE ALL", i18n.lang) : i18n.t("MUTE ALL", i18n.lang); color: engine.allMuted ? "#fff" : (bar.anyMute ? Theme.danger : Theme.muted); font.family: Theme.mono; font.pixelSize: 7; font.bold: true } MouseArea { anchors.fill: parent; onClicked: engine.toggleMuteAll() } }
                Rectangle { id: gb92; implicitWidth: Math.max(72, children[0].implicitWidth + 12); implicitHeight: 20; radius: 7; color: bar.anySolo ? Theme.amber : Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb92.color) } GradientStop { position: 1; color: Theme.btnBottom(gb92.color) } } Text { anchors.centerIn: parent; text: i18n.t("CLEAR SOLO", i18n.lang); color: bar.anySolo ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } MouseArea { anchors.fill: parent; enabled: bar.anySolo; onClicked: engine.clearSolo() } }
                Rectangle { id: gb93; implicitWidth: Math.max(80, children[0].implicitWidth + 12); implicitHeight: 20; radius: 7; color: Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb93.color) } GradientStop { position: 1; color: Theme.btnBottom(gb93.color) } } border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: i18n.t("RESET FADERS", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } MouseArea { anchors.fill: parent; onClicked: settings.confirmDestructive ? confirmReset.open() : engine.resetFaders() } }
                Rectangle { id: gb94; implicitWidth: Math.max(78, children[0].implicitWidth + 12); implicitHeight: 20; radius: 7; color: Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb94.color) } GradientStop { position: 1; color: Theme.btnBottom(gb94.color) } } border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: i18n.t("FLATTEN DSP", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } MouseArea { anchors.fill: parent; onClicked: settings.confirmDestructive ? confirmFlatten.open() : engine.flattenAllDsp() } }
                Rectangle { id: gb95; implicitWidth: Math.max(70, children[0].implicitWidth + 12); implicitHeight: 20; radius: 7; color: Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb95.color) } GradientStop { position: 1; color: Theme.btnBottom(gb95.color) } } border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: i18n.t("CLEAR CLIPS", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } MouseArea { anchors.fill: parent; onClicked: engine.clearClips() } }
                Rectangle { objectName: "limitAllBtn"; property int tick: 0; readonly property bool all: { tick; page.sTick; return engine.allChannelsLimited() } implicitWidth: laT.implicitWidth + 16; implicitHeight: 20; radius: 4; color: all ? Theme.amber : Theme.ov(0.06); border.color: Theme.lineSoft
                    Text { id: laT; anchors.centerIn: parent; text: i18n.t("LIMIT CHANNELS", i18n.lang); color: parent.all ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    MouseArea { anchors.fill: parent; onClicked: { engine.limitAllChannels(!parent.all); parent.tick++ } }
                    ToolTip.visible: laH.hovered && settings.tooltips; ToolTip.text: i18n.t("The channel limiter of every strip, on or off in one press: no channel can pass its ceiling.", i18n.lang); HoverHandler { id: laH } }
                Rectangle { id: gb96; objectName: "infUnusedBtn"; property string said: ""; implicitWidth: iuT.implicitWidth + 16; implicitHeight: 20; radius: 7; color: Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb96.color) } GradientStop { position: 1; color: Theme.btnBottom(gb96.color) } } border.color: Theme.lineSoft
                    Text { id: iuT; anchors.centerIn: parent; text: parent.said !== "" ? parent.said : i18n.t("AUTO -INF", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    MouseArea { anchors.fill: parent; onClicked: { parent.said = engine.infUnused() + i18n.t(" TO -INF", i18n.lang); iuR.restart() } } Timer { id: iuR; interval: 2000; onTriggered: parent.said = "" }
                    ToolTip.visible: iuH.hovered && settings.tooltips; ToolTip.text: i18n.t("Pulls the fader of every channel that has no input on this sound card down to -inf, so unused channels add no noise.", i18n.lang); HoverHandler { id: iuH } }
                Repeater {   // the group tools: DCA ASSIGN, AUTO DCA (proposes groups from what each channel plays), the DUCKER
                    model: [["dcaAssignKey", "DCA ASSIGN", "Put channels in DCA groups: a group is a strip on this page"], ["autoDcaKey", "AUTO DCA", "Listen to every channel and propose VOICES / MUSIC / INSTRUMENTS groups; unused channels are flagged"], ["duckerKey", "DUCKER", "DUCKER · VOICE OVER MUSIC: the music goes down while someone speaks"], ["loudKey", "LOUDNESS MANAGER", "LOUDNESS MANAGER: auto faders that ride each channel toward its loudness target, auto on/off for unused channels, and the master target"]]
                    delegate: Rectangle { objectName: modelData[0]; readonly property bool lit: modelData[0] === "duckerKey" ? engine.duckState.on : modelData[0] === "loudKey" && (engine.loudState.masterOn || engine.loudState.rides > 0 || engine.loudState.gates > 0); implicitWidth: dkT.implicitWidth + 16; implicitHeight: 20; radius: 7; color: lit ? Theme.emerald : Theme.ov(0.06); border.color: Theme.lineSoft
                        Text { id: dkT; anchors.centerIn: parent; text: i18n.t(modelData[1], i18n.lang); color: parent.lit ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: index === 0 ? dcaPanels.openAssign(page.selSt && page.selSt.dca > 0 ? page.selSt.dca : 1, page.sel) : index === 1 ? dcaPanels.openAuto() : index === 2 ? dcaPanels.openDucker() : dcaPanels.openLoudness() }
                        ToolTip.visible: dkH.hovered && settings.tooltips; ToolTip.text: i18n.t(modelData[2], i18n.lang); HoverHandler { id: dkH } } }
                Rectangle { width: 1; implicitHeight: 20; color: Theme.lineSoft }
                // RECORD: master + armed strips to WAV (Settings: folder, format)
                Rectangle { id: gb97; implicitWidth: recT.implicitWidth + 16; implicitHeight: 20; radius: 7; color: engine.recording ? Theme.danger : Qt.rgba(1, 0.165, 0.373, 0.18); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb97.color) } GradientStop { position: 1; color: Theme.btnBottom(gb97.color) } } border.color: Theme.danger
                    Text { id: recT; anchors.centerIn: parent; text: engine.recording ? "■ " + engine.recordSeconds.toFixed(1) + " s" : i18n.t("● REC", i18n.lang) + (engine.armedCount() ? " +" + engine.armedCount() : ""); color: engine.recording ? "#000" : Theme.danger; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                    MouseArea { anchors.fill: parent; onClicked: engine.recording ? engine.stopRecording() : engine.startRecording() }
                    ToolTip.visible: recHov.hovered; ToolTip.text: engine.recordMessage || (i18n.t("Record the master", i18n.lang) + (engine.armedCount() ? i18n.t(" and ", i18n.lang) + engine.armedCount() + i18n.t(" armed strip(s)", i18n.lang) : "") + i18n.t(" to WAV in ", i18n.lang) + engine.recordFolder + i18n.t(". Arm strips with the ● on each strip or MORE.", i18n.lang)); HoverHandler { id: recHov } }
                Rectangle { width: 1; implicitHeight: 20; color: Theme.lineSoft }
                Text { text: i18n.t("SCENES", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
                Repeater { model: 4
                    delegate: RowLayout { spacing: 1
                        readonly property var sc: engine.scenes[index]
                        Rectangle { id: gb98; implicitWidth: 34; implicitHeight: 20; radius: 7; color: sc && !sc.empty ? Qt.rgba(0.235, 0.784, 0.859, 0.18) : Theme.ov(0.05); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb98.color) } GradientStop { position: 1; color: Theme.btnBottom(gb98.color) } } border.color: sc && !sc.empty ? Theme.cyan : Theme.lineSoft
                            Text { anchors.centerIn: parent; text: "S" + (index + 1); color: sc && !sc.empty ? Theme.cyan : Theme.dim; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                            MouseArea { anchors.fill: parent; onClicked: { if (sc && !sc.empty) engine.recallScene(index) } } }
                        Rectangle { id: gb99; implicitWidth: 14; implicitHeight: 20; radius: 7; color: Theme.ov(0.05); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb99.color) } GradientStop { position: 1; color: Theme.btnBottom(gb99.color) } } border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: "●"; color: Theme.danger; font.pixelSize: 7 } MouseArea { anchors.fill: parent; onClicked: engine.storeScene(index, "") } } } }
                Item { Layout.fillWidth: true }
                // SOUND SCORE: the master judged on six counts, refreshed twice a second; click for the parts and what to do
                Rectangle { id: scoreBadge; objectName: "soundScore"; implicitWidth: scoreRow.implicitWidth + 14; implicitHeight: 20; radius: 4
                    property var sc: ({ valid: false }); readonly property color tone: !sc.valid ? Theme.dim : sc.total >= 90 ? Theme.emerald : sc.total >= 75 ? Theme.cyan : sc.total >= 60 ? Theme.amber : Theme.danger
                    color: Qt.rgba(tone.r, tone.g, tone.b, 0.16); border.color: tone
                    Timer { interval: 500; running: page.visible; repeat: true; triggeredOnStart: true; onTriggered: scoreBadge.sc = engine.soundScore() }
                    Row { id: scoreRow; anchors.centerIn: parent; spacing: 6
                        Text { text: i18n.t("SOUND SCORE", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: scoreBadge.sc.valid ? Math.round(scoreBadge.sc.total) + "  " + scoreBadge.sc.grade : "—"; color: scoreBadge.tone; font.family: Theme.mono; font.pixelSize: 10; font.bold: true; anchors.verticalCenter: parent.verticalCenter } }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: scorePop.open() }
                    Popup { id: scorePop; objectName: "soundScorePop"; margins: 8; y: parent.height + 4; x: parent.width - width; width: 420; padding: 12
                        background: Rectangle { radius: 8; color: Theme.cardSolid; border.color: scoreBadge.tone }
                        contentItem: Column { spacing: 8
                            Rectangle { id: gb100; objectName: "scoreFullView"; implicitWidth: fvT.implicitWidth + 16; implicitHeight: 20; radius: 7; color: Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb100.color) } GradientStop { position: 1; color: Theme.btnBottom(gb100.color) } } border.color: scoreBadge.tone   // the whole picture: gauge, parts, history, analyzer detail
                                Text { id: fvT; anchors.centerIn: parent; text: i18n.t("FULL VIEW ›", i18n.lang); color: scoreBadge.tone; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { scorePop.close(); page.go("score") } } }
                            Row { spacing: 10
                                Text { text: scoreBadge.sc.valid ? Math.round(scoreBadge.sc.total) : "—"; color: scoreBadge.tone; font.family: Theme.mono; font.pixelSize: 30; font.bold: true }
                                Column { anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                    Text { text: i18n.t("SOUND SCORE", i18n.lang) + (scoreBadge.sc.valid ? "  ·  " + i18n.t("GRADE", i18n.lang) + " " + scoreBadge.sc.grade : ""); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 10; font.bold: true }
                                    Text { width: 320; wrapMode: Text.WordWrap; text: scoreBadge.sc.valid ? i18n.t("The master right now: loudness, peaks, dynamics, tone, stereo and stability.", i18n.lang) : i18n.t("Play something: silence is not scored.", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8 } } }
                            Repeater { model: scoreBadge.sc.valid ? scoreBadge.sc.parts : []
                                delegate: Column { spacing: 3; width: 396; required property var modelData
                                    Row { spacing: 8
                                        Text { width: 80; text: i18n.t(modelData.name, i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
                                        Rectangle { width: 230; height: 8; radius: 4; anchors.verticalCenter: parent.verticalCenter; color: Theme.ov(0.08)
                                            Rectangle { width: parent.width * modelData.points / modelData.max; height: 8; radius: 4; color: modelData.points >= modelData.max * 0.9 ? Theme.emerald : modelData.points >= modelData.max * 0.6 ? Theme.amber : Theme.danger } }
                                        Text { text: modelData.points.toFixed(0) + " / " + modelData.max; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9 } }
                                    Text { width: 396; wrapMode: Text.WordWrap; text: i18n.t(modelData.tip ?? "", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 } } } } } }
                Rectangle { id: gbPlug; objectName: "plugsKey"; implicitWidth: Math.max(80, children[0].implicitWidth + 12); implicitHeight: 20; radius: 7; color: page.plugs ? Qt.rgba(0.98, 0.75, 0.14, 0.22) : Theme.ov(0.06); border.color: page.plugs ? Theme.amber : "transparent"; Text { anchors.centerIn: parent; text: i18n.t("PLUG IN", i18n.lang) + " ▾"; color: page.plugs ? Theme.amber : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: page.plugs = !page.plugs } }
                Rectangle { id: gb101; implicitWidth: Math.max(92, children[0].implicitWidth + 12); implicitHeight: 20; radius: 7; color: page.rack ? Qt.rgba(0.6, 0.4, 1, 0.22) : Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb101.color) } GradientStop { position: 1; color: Theme.btnBottom(gb101.color) } } border.color: page.rack ? "#a78bfa" : "transparent"; Text { anchors.centerIn: parent; text: i18n.t("PLUGIN RACK", i18n.lang); color: page.rack ? "#a78bfa" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: page.rack = !page.rack } }
            }
            }
            // generic parameter panel for a VST3 plug-in (no plug-in GUI is opened): one slider per parameter, the plug-in's own value text
            PluginEditor { id: plugEd; parent: Overlay.overlay }
            DcaPanels { id: dcaPanels }
            Popup { id: paramsPop; property int slot: 0; property string title: ""; property var model: []; x: (parent.width - width) / 2; y: 80; width: 460; height: Math.min(520, 70 + model.length * 30); modal: true; focus: true; closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                background: Rectangle { radius: 8; color: Theme.cardRaised; border.color: "#a78bfa" }
                Connections { target: engine; function onStripsChanged() { if (paramsPop.visible) paramsPop.model = engine.pluginParams(page.sel, paramsPop.slot) } }
                contentItem: ColumnLayout { spacing: 4
                    RowLayout { Layout.fillWidth: true; Text { text: paramsPop.title; color: "#a78bfa"; font.family: Theme.mono; font.pixelSize: 10; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight } Text { text: i18n.t("VST3 · generic controls", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 } Rectangle { id: gb102; implicitWidth: 20; implicitHeight: 18; radius: 7; color: Theme.ov(0.08); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb102.color) } GradientStop { position: 1; color: Theme.btnBottom(gb102.color) } } Text { anchors.centerIn: parent; text: "×"; color: Theme.muted } MouseArea { anchors.fill: parent; onClicked: paramsPop.close() } } }
                    Flickable { Layout.fillWidth: true; Layout.fillHeight: true; contentHeight: pcol.implicitHeight; clip: true
                        ColumnLayout { id: pcol; width: parent.width; spacing: 2
                            Repeater { model: paramsPop.model
                                delegate: RowLayout { Layout.fillWidth: true; spacing: 8
                                    Text { text: i18n.t(modelData.title ?? "", i18n.lang); color: modelData.bypass ? Theme.amber : Theme.ink; font.family: Theme.mono; font.pixelSize: 8; Layout.preferredWidth: 130; elide: Text.ElideRight }
                                    MSlider { Layout.fillWidth: true; from: 0; to: 1; stepSize: modelData.stepCount > 0 ? 1 / modelData.stepCount : 0; value: modelData.value; enabled: !modelData.readOnly; onMoved: engine.setPluginParam(page.sel, paramsPop.slot, modelData.id, value) }
                                    Text { text: i18n.t(modelData.text ?? "", i18n.lang) + (modelData.units ? " " + modelData.units : ""); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 8; Layout.preferredWidth: 90; elide: Text.ElideRight }
                                    Rectangle { implicitWidth: 16; implicitHeight: 14; radius: 2; color: Theme.ov(0.08); Text { anchors.centerIn: parent; text: "↺"; color: Theme.muted; font.pixelSize: 9 } MouseArea { anchors.fill: parent; onClicked: engine.setPluginParam(page.sel, paramsPop.slot, modelData.id, modelData.default) } } } } } }
                    Text { visible: paramsPop.model.length === 0; text: i18n.t("This plug-in exposes no parameters.", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 } } }
            // THE RACK'S CHOOSER (PluginChooser.qml): kinds on the left, the choices as cards, FIND across all of them. It used to be one
            // menu of some eighty lines (the channel stages, every effect and every VST found) that ran off the screen.
            PluginChooser { id: chooser; strip: page.sel
                onPicked: function (kind, name, builtIn) { if (!builtIn) plugEd.openFor(page.sel, chooser.slot, kind, name) }   // a VST or an effect opens in the AMFB panel at once
                onProQ: page.addProQ(page.sel, chooser.slot) }
            // THE STACK MENU: what goes into slot 1-4 of a channel. The user's own brands first (found by the plug-in scan, by vendor or name), then everything else.
            Menu { id: stackMenu; objectName: "stackMenu"; property int strip: 0; property int slot: 0; property bool full: false; property bool bypassed: false; width: 300
                palette.window: Theme.cardSolid; palette.windowText: Theme.ink; palette.base: Theme.cardSolid; palette.text: Theme.ink; palette.button: Theme.cardRaised; palette.buttonText: Theme.ink; palette.highlight: Theme.accent; palette.highlightedText: "#000"; palette.light: Theme.cardRaised; palette.midlight: Theme.cardRaised; palette.mid: Theme.line; palette.dark: Theme.line; palette.disabled.windowText: Theme.dim; palette.disabled.text: Theme.dim
                readonly property var found: { engine.vstCount; return engine.vstCatalog() }
                function ofBrand(re, notRe) { const r = []; for (const q of found) { const t = (q.vendor || "") + " " + (q.name || ""); if (re.test(t) && !(notRe && notRe.test(t))) r.push(q) } return r }
                readonly property var rembax: ofBrand(/rembax/i)
                readonly property var amfbix: ofBrand(/amfbix|amfb|amf x1|high res tuned/i, /rembax/i)
                function put(q) { engine.setPlugin(strip, slot, q.kind); if (!engine.openPluginWindow(strip, slot)) plugEd.openFor(strip, slot, q.kind, q.name) }
                MenuItem { enabled: false; text: i18n.t("STACK ", i18n.lang) + (stackMenu.slot + 1) + i18n.t(" of 4  ·  CH ", i18n.lang) + (stackMenu.strip + 1 < 10 ? "0" : "") + (stackMenu.strip + 1) }
                MenuSeparator {}
                MenuItem { enabled: false; text: "REMBAX Audio" }
                Repeater { model: stackMenu.rembax; delegate: MenuItem { objectName: "stackRembax" + index; text: "    " + modelData.name + (modelData.format ? "  ·" + modelData.format : ""); onTriggered: stackMenu.put(modelData) } }
                MenuItem { visible: stackMenu.rembax.length === 0; height: visible ? implicitHeight : 0; enabled: false; text: "    " + (engine.vstScanning ? i18n.t("looking for plug-ins …", i18n.lang) : i18n.t("not found on this computer", i18n.lang)) }
                MenuItem { enabled: false; text: "AMFBIX Audio" }
                Repeater { model: stackMenu.amfbix; delegate: MenuItem { objectName: "stackAmfbix" + index; text: "    " + modelData.name + (modelData.format ? "  ·" + modelData.format : ""); onTriggered: stackMenu.put(modelData) } }
                MenuItem { visible: stackMenu.amfbix.length === 0; height: visible ? implicitHeight : 0; enabled: false; text: "    " + (engine.vstScanning ? i18n.t("looking for plug-ins …", i18n.lang) : i18n.t("not found on this computer", i18n.lang)) }
                MenuSeparator {}
                MenuItem { objectName: "stackMore"; text: i18n.t("AmF X1 effects and other plug-ins ›", i18n.lang); onTriggered: { chooser.slot = stackMenu.slot; chooser.open() } }
                MenuItem { text: i18n.t("Rescan VST plug-ins", i18n.lang) + "  (" + engine.vstCount + ")"; onTriggered: settings.rescanVst() }
                MenuItem { visible: stackMenu.full; height: visible ? implicitHeight : 0; text: stackMenu.bypassed ? i18n.t("Switch on", i18n.lang) : i18n.t("Bypass", i18n.lang); onTriggered: engine.setPluginBypass(stackMenu.strip, stackMenu.slot, !stackMenu.bypassed) }
                MenuItem { visible: stackMenu.full && stackMenu.slot < 3; height: visible ? implicitHeight : 0; text: i18n.t("Move down (later in the chain)", i18n.lang); onTriggered: engine.movePlugin(stackMenu.strip, stackMenu.slot, stackMenu.slot + 1) }
                MenuItem { visible: stackMenu.full && stackMenu.slot > 0; height: visible ? implicitHeight : 0; text: i18n.t("Move up (earlier in the chain)", i18n.lang); onTriggered: engine.movePlugin(stackMenu.strip, stackMenu.slot, stackMenu.slot - 1) }
                MenuItem { objectName: "stackClear"; visible: stackMenu.full; height: visible ? implicitHeight : 0; text: i18n.t("Clear slot", i18n.lang); onTriggered: engine.setPlugin(stackMenu.strip, stackMenu.slot, "") }
            }
            AppPicker { id: stripPicker }
            Dialog { id: confirmReset; title: i18n.t("Reset every fader?", i18n.lang); modal: true; standardButtons: Dialog.Ok | Dialog.Cancel; anchors.centerIn: Overlay.overlay; onAccepted: engine.resetFaders(); Text { text: i18n.t("All 32 strips and the master go to 0 dB, pans to centre. Mutes, solos and DSP stay.", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; wrapMode: Text.WordWrap; width: 300 } }
            Dialog { id: confirmFlatten; title: i18n.t("Flatten the DSP of every channel?", i18n.lang); modal: true; standardButtons: Dialog.Ok | Dialog.Cancel; anchors.centerIn: Overlay.overlay; onAccepted: engine.flattenAllDsp(); Text { text: i18n.t("Gate, EQ, crossover, compressor, limiter, delay and polarity are switched off on all 32 channels. Faders, sends and names stay.", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; wrapMode: Text.WordWrap; width: 300 } }
        }
        // EDIT LAYOUT: every part that can be shown or hidden as a key (lit = shown), the strip width, RESET and DONE. The faders, the meters,
        // MUTE, SOLO and the names are not here: they always stay.
        Rectangle { objectName: "layoutEditor"; visible: page.editing; Layout.fillWidth: true; implicitHeight: leCol.implicitHeight + 20; radius: 6; color: Theme.card; border.width: 2; border.color: Theme.cyan
            ColumnLayout { id: leCol; anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 10; spacing: 8
                RowLayout { Layout.fillWidth: true; spacing: 8
                    Text { text: i18n.t("EDIT LAYOUT", i18n.lang); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 11; font.bold: true; font.letterSpacing: 2 }
                    Text { Layout.fillWidth: true; elide: Text.ElideRight; text: i18n.t("Press a key to show or hide that part. Faders, meters, MUTE, SOLO and names always stay.", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9 }
                    MKey { objectName: "layoutReset"; implicitWidth: 120; label: "RESET LAYOUT"; hue: Theme.amber; onHit: { settings.mixerLayout = ""; page.showTone = true; page.showInput = true; page.showPan = true; page.rack = true; page.sidePanel = true; page.monitorPanel = true } }
                    MKey { objectName: "layoutDone"; implicitWidth: 70; label: "DONE"; hue: Theme.cyan; on: true; onHit: page.editing = false } }
                Flow { Layout.fillWidth: true; spacing: 6
                    Repeater { model: [["STRIP", "TONE KNOBS", "p", "showTone"], ["STRIP", "INPUT", "p", "showInput"], ["STRIP", "PAN", "p", "showPan"], ["STRIP", "STACK 1-4", "l", "stack"],
                                       ["BESIDE THE FADER", "REC", "l", "rec"], ["BESIDE THE FADER", "AUTO", "l", "auto"], ["BESIDE THE FADER", "FX", "l", "fx"], ["BESIDE THE FADER", "EQ", "l", "eq"], ["BESIDE THE FADER", "PHASE", "l", "phase"], ["BESIDE THE FADER", "EASY KEYS", "l", "easy"],
                                       ["PANELS", "PLUG-IN RACK", "p", "rack"], ["PANELS", "CHANNEL OVERVIEW", "p", "sidePanel"], ["PANELS", "MASTER VU", "l", "masterVu"], ["PANELS", "MONITOR", "p", "monitorPanel"]]
                        delegate: Row { spacing: 4
                            Text { visible: index === 0 || modelData[0] !== ["STRIP", "STRIP", "STRIP", "STRIP", "BESIDE THE FADER", "BESIDE THE FADER", "BESIDE THE FADER", "BESIDE THE FADER", "BESIDE THE FADER", "BESIDE THE FADER", "PANELS", "PANELS", "PANELS", "PANELS"][index - 1]; anchors.verticalCenter: parent.verticalCenter; text: i18n.t(modelData[0], i18n.lang) + ":"; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8; font.bold: true; rightPadding: 2; leftPadding: index ? 10 : 0 }
                            MKey { objectName: "layout_" + modelData[3]; implicitWidth: Math.max(60, modelData[1].length * 7 + 18); label: modelData[1]; hue: Theme.cyan
                                on: modelData[2] === "l" ? !!page.lay[modelData[3]] : !!page[modelData[3]]
                                onHit: { if (modelData[2] === "l") page.setLay(modelData[3], !page.lay[modelData[3]]); else page[modelData[3]] = !page[modelData[3]] } } } } }
                RowLayout { Layout.fillWidth: true; spacing: 10
                    Text { text: i18n.t("STRIP WIDTH", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    MSlider { objectName: "layoutWidth"; Layout.preferredWidth: 260; from: 96; to: 180; stepSize: 2; value: page.lay.stripW; tint: Theme.cyan; onMoved: page.setLay("stripW", value) }
                    Text { text: page.lay.stripW + " px"; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 10; font.bold: true }
                    Item { Layout.fillWidth: true } } } }
        // PLUG IN ▾ (1.27.3.18): XLR / LINE IN, JACKS OUT and APPS as a selection on the MIXER page, not a page of its own
        PlugsPage { objectName: "plugsPanel"; visible: page.plugs; Layout.fillWidth: true; Layout.preferredHeight: 320 }
        // PLUGIN RACK: the insert slots of the selected channel (10 on BASIC, unlimited on PRO / STUDIO / MASTER), one card each. A built-in stage lights up when inserted; right-click or
        // BYP bypasses; ‹ › reorder; OPEN goes to the stage's page; a VST3 reference waits (amber) for the VST3 host.
        Rectangle {
            visible: page.rack && page.rackCompact
            Layout.fillWidth: true; implicitHeight: 30; radius: 8; color: Theme.card; border.color: "#a78bfa"
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10; spacing: 4
                Text { text: i18n.t("RACK", i18n.lang); color: "#a78bfa"; font.family: Theme.mono; font.pixelSize: 8; font.bold: true; font.letterSpacing: 2 }
                Text { text: i18n.t("CH ", i18n.lang) + (page.sel + 1 < 10 ? "0" : "") + (page.sel + 1); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8 }
                Repeater { model: page.selPlugins
                    delegate: Rectangle { visible: !!modelData.kind; implicitWidth: chipT.implicitWidth + 14; implicitHeight: 18; radius: 9
                        color: modelData.pending ? Qt.rgba(0.984, 0.749, 0.141, 0.18) : modelData.bypass ? Theme.ov(0.06) : Qt.rgba(0.6, 0.4, 1, 0.22); border.color: modelData.pending ? Theme.amber : modelData.bypass ? Theme.lineSoft : "#a78bfa"
                        Text { id: chipT; anchors.centerIn: parent; text: (modelData.slot + 1) + " " + (modelData.name.length > 14 ? i18n.t(modelData.name ?? "", i18n.lang).slice(0, 13) + "…" : i18n.t(modelData.name ?? "", i18n.lang)) + (modelData.format ? " ·" + modelData.format : ""); color: modelData.pending ? Theme.amber : modelData.bypass ? Theme.dim : Theme.ink; font.family: Theme.mono; font.pixelSize: 7; font.bold: !modelData.bypass }
                        MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton; onClicked: function (m) { if (m.button === Qt.RightButton) { engine.setPlugin(page.sel, modelData.slot, ""); return } if (modelData.vst && !modelData.pending) { paramsPop.slot = modelData.slot; paramsPop.title = modelData.name; paramsPop.model = engine.pluginParams(page.sel, modelData.slot); paramsPop.open() } else engine.setPluginBypass(page.sel, modelData.slot, !modelData.bypass) } }
                        ToolTip.visible: chipHov.hovered; ToolTip.text: i18n.t(modelData.name ?? "", i18n.lang) + (modelData.bypass ? i18n.t(" (bypassed)", i18n.lang) : "") + i18n.t("  ·  click: ", i18n.lang) + (modelData.vst ? i18n.t("parameters", i18n.lang) : i18n.t("bypass", i18n.lang)) + i18n.t("  ·  right-click: remove", i18n.lang); HoverHandler { id: chipHov } } }
                Rectangle { implicitWidth: 22; implicitHeight: 18; radius: 9; color: Theme.ov(0.06); border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: "+"; color: Theme.muted; font.pixelSize: 11 }
                    MouseArea { anchors.fill: parent; onClicked: { var free = -1; for (var k = 0; k < page.selPlugins.length; k++) if (!page.selPlugins[k].kind) { free = k; break } if (free >= 0) { chooser.slot = free; chooser.open() } } } }
                Item { Layout.fillWidth: true }
                Text { text: engine.pluginCount(page.sel) + "/10"; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
                Rectangle { id: gb103; implicitWidth: Math.max(56, children[0].implicitWidth + 12); implicitHeight: 18; radius: 7; color: Theme.ov(0.06); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb103.color) } GradientStop { position: 1; color: Theme.btnBottom(gb103.color) } } border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: i18n.t("EXPAND ▾", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } MouseArea { anchors.fill: parent; onClicked: { page.rackCompact = false; settings.rackCompactDefault = false } } }
            }
        }
        Rectangle {
            objectName: "rackBar"; visible: page.rack && !page.rackCompact
            Layout.fillWidth: true; implicitHeight: 58; radius: 6; color: Theme.card; border.color: Theme.line
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10; spacing: 6
                ColumnLayout { spacing: 2; Layout.preferredWidth: 96
                    Rectangle { implicitWidth: Math.max(60, children[0].implicitWidth + 12); implicitHeight: 12; radius: 3; color: Theme.ov(0.06); border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: i18n.t("COMPACT ▴", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 6; font.bold: true } MouseArea { anchors.fill: parent; onClicked: { page.rackCompact = true; settings.rackCompactDefault = true } } }
                    Text { text: i18n.t("PLUGIN RACK", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; font.letterSpacing: 2
                        ToolTip.visible: rackTitleHover.hovered; ToolTip.text: i18n.t("chain: Ø → DLY → GATE → X → EQ → COMP → LIM", i18n.lang); HoverHandler { id: rackTitleHover } }
                    Text { text: i18n.t("CH ", i18n.lang) + (page.sel + 1 < 10 ? "0" : "") + (page.sel + 1) + "  " + (page.selSt ? page.selSt.name : ""); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; elide: Text.ElideRight; Layout.preferredWidth: 96 }
                    Text { text: (page.sTick, engine.pluginCount(page.sel)) + i18n.t(" of ", i18n.lang) + (engine.pluginSlotLimit >= 64 ? i18n.t("unlimited", i18n.lang) : engine.pluginSlotLimit) + i18n.t(" used", i18n.lang) + ""; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
                    RowLayout { visible: engine.pluginSlotLimit > 10; spacing: 3
                        Rectangle { implicitWidth: 18; implicitHeight: 14; radius: 3; color: Theme.ov(0.08); Text { anchors.centerIn: parent; text: "‹"; color: Theme.ink; font.pixelSize: 10 } MouseArea { anchors.fill: parent; onClicked: page.rackBank = Math.max(0, page.rackBank - 1) } }
                        Text { text: (page.rackBank * 10 + 1) + " - " + Math.min(engine.pluginSlotLimit, page.rackBank * 10 + 10); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                        Rectangle { implicitWidth: 18; implicitHeight: 14; radius: 3; color: Theme.ov(0.08); Text { anchors.centerIn: parent; text: "›"; color: Theme.ink; font.pixelSize: 10 } MouseArea { anchors.fill: parent; onClicked: page.rackBank = Math.min(Math.ceil(engine.pluginSlotLimit / 10) - 1, page.rackBank + 1) } } }
 }   // (the signal chain line moved to the title's tooltip: it ran out of the rack bar)
                Repeater { model: page.selPlugins.slice(page.rackBank * 10, page.rackBank * 10 + 10)   // ten slots at a time; the bank buttons page through the rest
                    // THE STACK: slots 1, 2, 3 and 4 are always drawn, in the order the sound passes them (1 › 2 › 3 › 4), named by what is in them;
                    // an empty one says "+ insert" and opens the stack menu (REMBAX Audio and AMFBIX Audio first). Beyond the stack:
                    // one card for each effect that is in (the empty slots are not drawn: ADD EFFECT at the end fills the next one);
                    // the small keys (move, open, remove) show when the pointer is over the card
                    delegate: Rectangle { id: rcard; objectName: "rackCard" + modelData.slot; visible: !empty || inStack; Layout.preferredWidth: 132; Layout.fillHeight: true; Layout.topMargin: 7; Layout.bottomMargin: 7; radius: 6
                        readonly property bool inStack: modelData.slot < 4   // THE STACK
                        readonly property bool empty: !modelData.kind
                        readonly property bool hot: rcHov.hovered
                        HoverHandler { id: rcHov }
                        color: empty ? Theme.ov(hot ? 0.07 : 0.03) : modelData.pending ? Qt.rgba(0.984, 0.749, 0.141, 0.12) : modelData.bypass ? Theme.ov(0.05) : Theme.ov(0.09)
                        border.color: modelData.pending ? Theme.amber : hot ? "#a78bfa" : empty ? Theme.lineSoft : Theme.line
                        Rectangle { x: 1; y: 4; width: 3; height: parent.height - 8; radius: 1.5; color: empty ? Theme.lineSoft : modelData.pending ? Theme.amber : modelData.bypass ? Theme.dim : "#a78bfa" }
                        Text { visible: rcard.inStack && modelData.slot < 3; anchors.left: parent.right; anchors.leftMargin: -1; anchors.verticalCenter: parent.verticalCenter; width: 8; horizontalAlignment: Text.AlignHCenter; text: "›"; color: "#a78bfa"; font.pixelSize: 11; font.bold: true; z: 2 }   // 1 › 2 › 3 › 4
                        ColumnLayout { anchors.fill: parent; anchors.margins: 4; anchors.leftMargin: 9; spacing: 2
                            RowLayout { Layout.fillWidth: true; spacing: 2
                                Text { text: rcard.inStack ? i18n.t("STACK", i18n.lang) + " " + (modelData.slot + 1) : (modelData.slot + 1 < 10 ? "0" : "") + (modelData.slot + 1); color: rcard.inStack && !empty ? "#a78bfa" : Theme.dim; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                                Text { visible: !empty && /rembax|amfbix/i.test(modelData.name ?? ""); text: /rembax/i.test(modelData.name ?? "") ? "REMBAX" : "AMFBIX"; color: Theme.amber; font.family: Theme.mono; font.pixelSize: 6; font.bold: true }
                                Item { Layout.fillWidth: true }
                                Rectangle { visible: !empty; implicitWidth: 24; implicitHeight: 11; radius: 2; color: modelData.pending ? Theme.amber : modelData.bypass ? Theme.ov(0.1) : Theme.emerald; Text { anchors.centerIn: parent; text: modelData.pending ? i18n.t("WAIT", i18n.lang) : modelData.bypass ? i18n.t("BYP", i18n.lang) : i18n.t("ON", i18n.lang); color: modelData.bypass && !modelData.pending ? Theme.muted : "#000"; font.family: Theme.mono; font.pixelSize: 6; font.bold: true } MouseArea { anchors.fill: parent; enabled: !modelData.pending; onClicked: engine.setPluginBypass(page.sel, modelData.slot, !modelData.bypass) } } }
                            Text { Layout.fillWidth: true; text: empty ? i18n.t("+ insert", i18n.lang) : (modelData.name + (modelData.format ? "  ·" + modelData.format : "")); color: empty ? Theme.dim : modelData.pending ? Theme.amber : modelData.bypass ? Theme.muted : Theme.ink; font.family: Theme.mono; font.pixelSize: 8; font.bold: !empty; elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
                                MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton; onClicked: function (m) { engine.selectedStrip = page.sel; if (m.button === Qt.RightButton && !empty) { engine.setPluginBypass(page.sel, modelData.slot, !modelData.bypass); return }
                                    if (empty) { page.stackPick(page.sel, modelData.slot, false, rcard); return }   // an empty stack slot: the stack menu (the brands first)
                                    chooser.slot = modelData.slot; chooser.open() } } }
                            RowLayout { Layout.fillWidth: true; spacing: 2; visible: !empty; opacity: rcard.hot || modelData.pending ? 1 : 0.0
                                Rectangle { implicitWidth: 14; implicitHeight: 12; radius: 2; color: Theme.ov(0.08); Text { anchors.centerIn: parent; text: "‹"; color: Theme.muted; font.pixelSize: 9 } MouseArea { anchors.fill: parent; enabled: modelData.slot > 0; onClicked: engine.movePlugin(page.sel, modelData.slot, modelData.slot - 1) } }
                                Rectangle { implicitWidth: 14; implicitHeight: 12; radius: 2; color: Theme.ov(0.08); Text { anchors.centerIn: parent; text: "›"; color: Theme.muted; font.pixelSize: 9 } MouseArea { anchors.fill: parent; enabled: modelData.slot < engine.pluginSlotLimit - 1; onClicked: engine.movePlugin(page.sel, modelData.slot, modelData.slot + 1) } }
                                Item { Layout.fillWidth: true }
                                Rectangle { visible: modelData.builtIn; implicitWidth: 30; implicitHeight: 12; radius: 2; color: Qt.rgba(0.235, 0.784, 0.859, 0.18); Text { anchors.centerIn: parent; text: i18n.t("OPEN", i18n.lang); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 6; font.bold: true } MouseArea { anchors.fill: parent; onClicked: page.go(modelData.kind === "miceq" ? "miceq" : modelData.kind === "gate" ? "gate" : modelData.kind === "comp" ? "dyn" : "dsp") } }
                                Rectangle { visible: modelData.vst && !modelData.pending; implicitWidth: 36; implicitHeight: 12; radius: 2; color: Qt.rgba(0.6, 0.4, 1, 0.3); Text { anchors.centerIn: parent; text: i18n.t("EDIT", i18n.lang); color: "#a78bfa"; font.family: Theme.mono; font.pixelSize: 6; font.bold: true } MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton; onClicked: function (m) { if (m.button === Qt.RightButton) engine.openPluginWindow(page.sel, modelData.slot); else plugEd.openFor(page.sel, modelData.slot, modelData.kind, modelData.name) } } }
                                Rectangle { visible: modelData.pending; implicitWidth: 30; implicitHeight: 12; radius: 2; color: Qt.rgba(0.984, 0.749, 0.141, 0.3); Text { anchors.centerIn: parent; text: i18n.t("WHY?", i18n.lang); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 6; font.bold: true } ToolTip.visible: whyHov.hovered; ToolTip.text: (modelData.error || i18n.t("The plug-in could not be loaded.", i18n.lang)) + "  ·  " + i18n.t("Click to try again.", i18n.lang); HoverHandler { id: whyHov } MouseArea { anchors.fill: parent; onClicked: engine.retryPlugins() } }
                                Rectangle { implicitWidth: 14; implicitHeight: 12; radius: 2; color: Qt.rgba(1, 0.165, 0.373, 0.25); Text { anchors.centerIn: parent; text: "×"; color: Theme.danger; font.pixelSize: 9 } MouseArea { anchors.fill: parent; onClicked: engine.setPlugin(page.sel, modelData.slot, "") } } } } } }
                Rectangle { objectName: "rackAdd"; Layout.preferredWidth: 118; Layout.fillHeight: true; Layout.topMargin: 7; Layout.bottomMargin: 7; radius: 6; color: addHov.hovered ? Theme.ov(0.10) : "transparent"; border.color: addHov.hovered ? "#a78bfa" : Theme.line
                    readonly property int free: { for (let k = 0; k < page.selPlugins.length; ++k) if (!page.selPlugins[k].kind) return k; return -1 }
                    visible: free >= 0
                    HoverHandler { id: addHov; cursorShape: Qt.PointingHandCursor }
                    Text { anchors.centerIn: parent; text: "+  " + i18n.t("ADD EFFECT", i18n.lang); color: addHov.hovered ? "#a78bfa" : Theme.muted; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; font.letterSpacing: 1 }
                    MouseArea { anchors.fill: parent; onClicked: { engine.selectedStrip = page.sel; chooser.slot = parent.free; chooser.open() } } }
                Item { Layout.fillWidth: true }
            }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
            BankColumn { Layout.fillHeight: true; current: page.bankLayer; editing: page.editing; moving: page.moving
                onPick: function (l) { page.pickLayer(l) }
                onToggleEdit: page.editing = !page.editing
                onToggleMove: { page.moving = !page.moving; page.moveFrom = -1 } }
            Rectangle {
                Layout.fillWidth: true; Layout.fillHeight: true; radius: Theme.radius; color: Theme.card; border.color: Theme.line; clip: true
                Flickable {
                    // FIT THE SCREEN: the strips never push the page (or the window) bigger: wider than the room they scroll sideways, and
                    // on a short window (1366 x 768, 1280 x 720) they keep the height a strip needs and scroll up and down instead of
                    // being cut off at the bottom
                    id: stripsFlick; objectName: "stripsFlick"
                    onHeightChanged: page.stripViewH = Math.round(height); Component.onCompleted: page.stripViewH = Math.round(height)
                    anchors.fill: parent; anchors.margins: 8
                    contentWidth: strips.implicitWidth; contentHeight: Math.max(height, page.stripMinH)
                    flickableDirection: Flickable.HorizontalAndVerticalFlick; boundsBehavior: Flickable.StopAtBounds
                    ScrollIndicator.vertical: ScrollIndicator { }
                    Row {
                        id: strips
                        spacing: 4
                        height: parent.height
                        Repeater {
                            model: engine.strips
                            delegate: Item {
                                id: stripItem
                                clip: true   // nothing of a strip draws over its neighbour (popups and menus open in the overlay, not here)
                                readonly property int stripIdx: index
                                readonly property bool inBank: page.allCh || (!page.big && page.bank === 2) || Math.floor(index / 16) === page.bank   // not the effective visibility: hiding the page must not collapse every strip to 0 wide and re-lay the row on re-open
                                visible: inBank
                                width: inBank ? (page.sendView ? 124 : page.lay.stripW) : 0
                                height: strips.height
                                readonly property int ver: engine.stripVer(index, page.sTick)
                                property var st: { ver; return engine.stripLite(index) }
                                property var mt: inBank && page.tick >= 0 ? (page.tick, engine.meterAt(index)) : undefined   // the other bank's strips are hidden: their meters are not read
                                property color sc: Theme.stripColors[st ? st.color : 0]
                                property bool selected: page.sel === index
                                // BUILT ON DEMAND: a console of up to 32 strips builds them all at once, as ever; of a larger one (EXTEND, ULTIMATE: up to
                                // 300) only the strips of a page that has been opened are built, so the page opens as fast with 300 strips as with 32.
                                property bool built: index < 32
                                onVisibleChanged: if (visible) built = true
                                Component.onCompleted: if (visible) built = true
                                Loader { anchors.fill: parent; active: stripItem.built; sourceComponent: Component { Item {
                                Rectangle { anchors.fill: parent; radius: 6; color: selected ? Theme.ov(0.06) : (index % 2 ? Theme.ov(0.025) : (Theme.dark ? Qt.rgba(0, 0, 0, 0.25) : Qt.rgba(0, 0, 0, 0.05))); border.color: selected ? Theme.ink : Theme.lineSoft; border.width: selected ? 1.5 : 1
                                    MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton; onPressed: function (m) { engine.selectedStrip = index; if (page.moving && m.button === Qt.LeftButton) { page.moveTap(index); m.accepted = true; return } if (m.button === Qt.RightButton) { page.openStripMenu(index); m.accepted = true } else m.accepted = false } } }
                                // THE STRIP'S OWN COLOUR: a soft wash from the top (stronger on the selected strip) and a lit cap
                                Rectangle { anchors.fill: parent; anchors.margins: 1; radius: 6
                                    gradient: Gradient { GradientStop { position: 0; color: Qt.rgba(stripItem.sc.r, stripItem.sc.g, stripItem.sc.b, stripItem.selected ? 0.42 : 0.26) } GradientStop { position: 0.30; color: Qt.rgba(stripItem.sc.r, stripItem.sc.g, stripItem.sc.b, stripItem.selected ? 0.14 : 0.07) } GradientStop { position: 0.75; color: Qt.rgba(stripItem.sc.r, stripItem.sc.g, stripItem.sc.b, 0.04) } GradientStop { position: 1; color: Qt.rgba(stripItem.sc.r, stripItem.sc.g, stripItem.sc.b, stripItem.selected ? 0.14 : 0.08) } } }
                                Rectangle { anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; anchors.margins: 1; height: 5; radius: 3; color: sc
                                    Rectangle { anchors.top: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 10; gradient: Gradient { GradientStop { position: 0; color: Qt.rgba(stripItem.sc.r, stripItem.sc.g, stripItem.sc.b, 0.45) } GradientStop { position: 1; color: "transparent" } } } }
                                Rectangle { anchors.fill: parent; radius: 6; color: "transparent"; border.width: 1; border.color: Qt.rgba(stripItem.sc.r, stripItem.sc.g, stripItem.sc.b, 0.9); visible: stripItem.selected }
                                // MOVE: the whole strip takes the tap (first: the strip to move, lit; second: where it goes)
                                Rectangle { anchors.fill: parent; z: 9; radius: 6; visible: page.moving; color: page.moveFrom === index ? Qt.rgba(Theme.cyan.r, Theme.cyan.g, Theme.cyan.b, 0.30) : Qt.rgba(0, 0, 0, 0.18); border.color: Theme.cyan; border.width: page.moveFrom === index ? 2 : 1
                                    Text { anchors.centerIn: parent; text: page.moveFrom < 0 ? i18n.t("PICK", i18n.lang) : page.moveFrom === index ? i18n.t("MOVING", i18n.lang) : i18n.t("HERE", i18n.lang); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: page.moveTap(index) } }
                                // beyond the licence: the strip is muted in the engine and shown locked; a click opens LICENSE
                                Rectangle { anchors.fill: parent; z: 10; radius: 6; color: Qt.rgba(0, 0, 0, 0.72); visible: index >= engine.licensedChannels
                                    ColumnLayout { anchors.centerIn: parent; spacing: 6
                                        Text { Layout.alignment: Qt.AlignHCenter; text: "⊘"; color: Theme.amber; font.pixelSize: 18 }
                                        Text { Layout.alignment: Qt.AlignHCenter; text: i18n.t("CH ", i18n.lang) + (index + 1); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                                        Text { Layout.alignment: Qt.AlignHCenter; text: index < 20 ? i18n.t("PRO", i18n.lang) : index < 32 ? i18n.t("STUDIO", i18n.lang) : i18n.t("ULTIMATE", i18n.lang); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                                        Text { Layout.alignment: Qt.AlignHCenter; text: i18n.t("UNLOCK ›", i18n.lang); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 7 } }
                                    MouseArea { anchors.fill: parent; onClicked: page.go("renew") } }
                                ColumnLayout {
                                    id: stripCol
                                    anchors.fill: parent; anchors.margins: 4; anchors.topMargin: 6; spacing: 3
                                    readonly property int room: page.stripViewH - 380 - (stk.visible ? stk.height + 4 : 0) - (tone.visible ? tone.height + 3 : 0)   // what is left for the easy keys and the big VU
                                    readonly property bool easyRoom: room >= 78
                                    function needs() { if (stripItem.inBank && implicitHeight + 12 > page.stripNeed) page.stripNeed = Math.ceil(implicitHeight + 12) }
                                    onImplicitHeightChanged: needs(); Component.onCompleted: needs()
                                    readonly property int nt: page.needTick; onNtChanged: needs()
                                    // THE NAME PLATE: the channel number and its name, large, on the channel's own colour
                                    // 1.27: a coloured tab: the strip's kind (mic / instrument / FX / headphones; click to change), its number, its name
                                    Rectangle { Layout.fillWidth: true; implicitHeight: 32; radius: Theme.radiusS; color: Qt.rgba(stripItem.sc.r, stripItem.sc.g, stripItem.sc.b, st && st.effectiveMute ? 0.30 : 0.92)
                                        Icon { id: kindIc; objectName: "stripKind" + index; anchors.left: parent.left; anchors.leftMargin: 4; anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16; name: page.stripKind(index, st ? st.name : ""); color: "#0b0f14"
                                            MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: { kindMenu.strip = index; kindMenu.popup() } } }
                                        Text { id: chNum; anchors.left: kindIc.right; anchors.leftMargin: 3; anchors.verticalCenter: parent.verticalCenter; text: index + 1; color: "#0b0f14"; opacity: 0.7; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                                        TextInput { anchors.left: chNum.right; anchors.leftMargin: 3; anchors.right: parent.right; anchors.rightMargin: 3; anchors.verticalCenter: parent.verticalCenter; clip: true; text: st ? st.name : ""; color: "#0b0f14"; font.family: Theme.sans; font.pixelSize: 10; font.bold: true; horizontalAlignment: Text.AlignHCenter; selectByMouse: true; onEditingFinished: engine.setName(index, text); onActiveFocusChanged: if (activeFocus) engine.selectedStrip = index } }
                                    // INPUT: which device input feeds this strip (click: pick another, or none)
                                    Rectangle { visible: page.showInput; Layout.fillWidth: true; implicitHeight: 14; radius: 3; color: Qt.rgba(0.2, 0.9, 0.5, 0.12); border.color: inPop.visible ? Theme.emerald : "transparent"
                                        property int route: page.sendsTick >= 0 && engine.inputRoutes[index] !== undefined ? engine.inputRoutes[index] : -1
                                        Text { anchors.centerIn: parent; width: parent.width - 4; elide: Text.ElideMiddle; horizontalAlignment: Text.AlignHCenter; text: parent.route >= 0 ? (page.sendsTick >= 0 ? engine.inputLabel(parent.route) : "") : i18n.t("IN —", i18n.lang); color: parent.route >= 0 && engine.running ? Theme.emerald : Theme.dim; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                                        ToolTip.visible: inH.hovered && settings.tooltips; ToolTip.text: parent.route >= 272 ? engine.inputLabel(parent.route) : parent.route >= 0 ? (engine.running ? i18n.t("Input ", i18n.lang) + (parent.route + 1) + i18n.t(" of ", i18n.lang) + engine.inputDeviceName + " (" + engine.backend.toUpperCase() + ")" : i18n.t("Input ", i18n.lang) + (parent.route + 1) + i18n.t(": the engine is not running", i18n.lang)) : i18n.t("No input: this strip takes no device channel", i18n.lang); HoverHandler { id: inH }
                                        MouseArea { anchors.fill: parent; onClicked: { engine.selectedStrip = index; inPop.open() } }
                                        Popup { id: inPop; y: parent.height + 2; width: 190; padding: 6; modal: false; closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                                            property var progs: []; onAboutToShow: progs = apps.programs()   // APP CAPTURE: the programs that play sound now
                                            background: Rectangle { radius: 6; color: Theme.cardRaised; border.color: Theme.emerald }
                                            contentItem: ColumnLayout { id: inCol; spacing: 2
                                                Text { text: i18n.t("INPUT → CH ", i18n.lang) + (index + 1); color: Theme.emerald; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                                                // PORT: the inputs of the running device. On an audio interface they are its XLR / line sockets ("XLR 1" ...); a green dot = that
                                                // port carries a signal now. AUTO: this channel follows the port that carries the signal (nothing can see a cable, only a signal).
                                                property var ports: []; readonly property bool xlr: (inPop.visible, engine.inputIsInterface())
                                                Timer { interval: 200; repeat: true; running: inPop.visible; triggeredOnStart: true; onTriggered: inCol.ports = engine.inputPorts() }
                                                Text { Layout.fillWidth: true; elide: Text.ElideRight; text: (inCol.xlr ? i18n.t("XLR PORT", i18n.lang) : i18n.t("PORT", i18n.lang)) + (engine.inputDeviceName !== "" ? "  ·  " + engine.inputDeviceName : ""); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 6; font.bold: true }
                                                Flow { Layout.fillWidth: true; spacing: 3
                                                    Rectangle { objectName: "inPortAuto" + index; readonly property bool on: (engine.inputRoutes, engine.xlrAuto(page.sel)); visible: engine.deviceInputs > 1; implicitWidth: 34; implicitHeight: 16; radius: 3; color: on ? Theme.cyan : Theme.ov(0.08); border.color: Theme.cyan
                                                        Text { anchors.centerIn: parent; text: i18n.t("AUTO", i18n.lang); color: parent.on ? "#000" : Theme.cyan; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                                                        ToolTip.visible: apH.hovered; ToolTip.delay: 400; ToolTip.text: i18n.t("AUTO: this channel moves to the port that carries a signal when its own port has been silent for 1.5 seconds", i18n.lang); HoverHandler { id: apH }
                                                        MouseArea { anchors.fill: parent; onClicked: engine.setXlrAuto(page.sel, !parent.on) } }
                                                    Repeater { model: Math.max(0, engine.deviceInputs) + 1
                                                        delegate: Rectangle { property int inp: index - 1; readonly property var pt: inp >= 0 && inp < inCol.ports.length ? inCol.ports[inp] : null
                                                            objectName: "inPort" + inp; implicitWidth: inCol.xlr && inp >= 0 ? 40 : 30; implicitHeight: 16; radius: 3; color: engine.inputRoutes[page.sel] === inp ? Theme.emerald : Theme.ov(0.08)
                                                            Text { anchors.centerIn: parent; text: inp < 0 ? "—" : (inCol.xlr ? "XLR " : "") + (inp + 1); color: engine.inputRoutes[page.sel] === inp ? "#000" : Theme.ink; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                                                            Rectangle { visible: !!(parent.pt && parent.pt.live); anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 1; width: 5; height: 5; radius: 2.5; color: "#22e06b"; border.width: 1; border.color: "#000" }   // signal on this port
                                                            MouseArea { anchors.fill: parent; onClicked: { engine.setXlrAuto(page.sel, false); engine.setInputRoute(page.sel, inp); inPop.close() } } } }
                                                    Text { visible: engine.deviceInputs <= 0; text: i18n.t("no device open", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 } }
                                                // A PROGRAM on this strip (APP CAPTURE): mono here, or stereo here and on the next strip
                                                RowLayout { Layout.fillWidth: true; Layout.topMargin: 4; spacing: 4
                                                    Text { Layout.fillWidth: true; text: i18n.t("PROGRAM → CH ", i18n.lang) + (index + 1); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                                                    Rectangle { objectName: "inProgPicker"; implicitWidth: pkT2.implicitWidth + 10; implicitHeight: 16; radius: 3; color: Theme.cyan
                                                        Text { id: pkT2; anchors.centerIn: parent; text: i18n.t("WITH PICTURES…", i18n.lang); color: "#000"; font.family: Theme.mono; font.pixelSize: 6; font.bold: true }
                                                        MouseArea { anchors.fill: parent; onClicked: { inPop.close(); stripPicker.show(page.sel) } } } }
                                                Rectangle { objectName: "inYoutube" + index; Layout.fillWidth: true; implicitHeight: 16; radius: 3; color: Qt.rgba(1, 0, 0, 0.18); border.color: "#ff3b3b"
                                                    Text { anchors.centerIn: parent; text: i18n.t("▶ YOUTUBE (LIVE ONLY)", i18n.lang); color: "#ff6b6b"; font.family: Theme.mono; font.pixelSize: 6; font.bold: true }
                                                    MouseArea { anchors.fill: parent; onClicked: { apps.youtube(page.sel, true); inPop.close() } } }
                                                Text { visible: inPop.progs.length === 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: apps.available ? i18n.t("no program plays sound now", i18n.lang) : i18n.t("needs Windows 10 (2004) or later", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
                                                Repeater { model: inPop.progs
                                                    delegate: RowLayout { Layout.fillWidth: true; spacing: 3
                                                        Text { Layout.fillWidth: true; text: modelData.name; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 7; font.bold: true; elide: Text.ElideRight }
                                                        Rectangle { objectName: "inProgMono" + index; implicitWidth: 34; implicitHeight: 16; radius: 3; color: Theme.ov(0.08); border.color: Theme.emerald
                                                            Text { anchors.centerIn: parent; text: i18n.t("MONO", i18n.lang); color: Theme.emerald; font.family: Theme.mono; font.pixelSize: 6; font.bold: true }
                                                            MouseArea { anchors.fill: parent; onClicked: { apps.capture(modelData.id, modelData.name, page.sel, false); inPop.close() } } }
                                                        Rectangle { objectName: "inProgStereo" + index; implicitWidth: 40; implicitHeight: 16; radius: 3; color: Theme.ov(0.08); border.color: Theme.cyan
                                                            Text { anchors.centerIn: parent; text: i18n.t("STEREO", i18n.lang); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 6; font.bold: true }
                                                            MouseArea { anchors.fill: parent; onClicked: { apps.capture(modelData.id, modelData.name, page.sel, true); inPop.close() } } } } } } } }
                                    // YOUTUBE (live only): the badge and the video title, from the browser window that plays it
                                    Rectangle { objectName: "ytBadge" + index; visible: apps.youtubeStrips.indexOf(index) >= 0; Layout.fillWidth: true; implicitHeight: 14; radius: 3; color: Qt.rgba(1, 0, 0, 0.22); border.color: "#ff3b3b"
                                        Text { anchors.fill: parent; anchors.leftMargin: 3; anchors.rightMargin: 3; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; text: i18n.t("YOUTUBE", i18n.lang) + (apps.youtubeTitle !== "" ? " · " + apps.youtubeTitle : ""); color: "#ff6b6b"; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                                        ToolTip.visible: ytH.hovered; ToolTip.text: (apps.youtubeTitle !== "" ? apps.youtubeTitle + " — " : "") + i18n.t("live only: not recorded", i18n.lang); HoverHandler { id: ytH } }
                                    StripTone { id: tone; visible: page.showTone && page.stripViewH >= 820; Layout.alignment: Qt.AlignHCenter; strip: index; st: stripItem.st }
                                    RowLayout { visible: !page.simple; Layout.fillWidth: true; spacing: 2
                                        Rectangle { implicitWidth: 14; implicitHeight: 12; radius: 4; color: st && st.armed ? Qt.rgba(1, 0.165, 0.373, 0.85) : Theme.ov(0.05); border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: "●"; color: st && st.armed ? "#0b0f14" : Theme.dim; font.pixelSize: 7 } MouseArea { anchors.fill: parent; onClicked: engine.setArmed(index, !(st && st.armed)) } ToolTip.visible: armHov.hovered; ToolTip.text: i18n.t("Arm CH ", i18n.lang) + (index + 1) + i18n.t(" for recording", i18n.lang); HoverHandler { id: armHov } }
                                        Rectangle { implicitWidth: 24; implicitHeight: 12; radius: 4; color: st && st.link ? Theme.harm(stripItem.sc) : Theme.ov(0.05); border.color: Theme.lineSoft; Text { anchors.centerIn: parent; text: index % 2 ? "⟵L" : "L⟶"; color: st && st.link ? "#0b0f14" : Theme.muted; font.family: Theme.mono; font.pixelSize: 6; font.bold: true } MouseArea { anchors.fill: parent; onClicked: engine.setLink(index, !(st && st.link)) } ToolTip.visible: lnkHov.hovered; ToolTip.text: i18n.t("Stereo link with CH ", i18n.lang) + ((index ^ 1) + 1) + i18n.t(": gain, mute, solo follow, pan mirrors", i18n.lang); HoverHandler { id: lnkHov } }
                                        // ♪ MUSIC INPUT: this channel carries music (a player, a band, backing tracks): DUAL LISTEN ON, the DUAL LISTEN EQ in its rack
                                        // in place of the 3-band channel EQ (the same switch as TONE (EQ) → DUAL LISTEN). Off: back to the 3-band EQ.
                                        Rectangle { id: musB; objectName: "musicIn" + index; implicitWidth: 16; implicitHeight: 12; radius: 4
                                            readonly property int slot: { st; const sl = engine.plugins(index); for (let k = 0; k < sl.length; ++k) if (sl[k].kind === "fx:dualeq") return k; return -1 }
                                            color: slot >= 0 ? Theme.harm(stripItem.sc) : Theme.ov(0.05); border.color: Theme.lineSoft
                                            Text { anchors.centerIn: parent; text: "♪"; color: musB.slot >= 0 ? "#0b0f14" : Theme.muted; font.pixelSize: 8; font.bold: true }
                                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                                onClicked: { if (musB.slot >= 0) engine.setPlugin(index, musB.slot, ""); else if (engine.addToRack(index, "fx:dualeq") < 0) page.note = i18n.t("The rack of this channel is full.", i18n.lang) } }
                                            ToolTip.visible: musH.hovered && settings.tooltips; ToolTip.text: musB.slot >= 0 ? i18n.t("MUSIC INPUT: DUAL LISTEN ON. Click to go back to the 3-band EQ.", i18n.lang) : i18n.t("MUSIC INPUT: click to switch DUAL LISTEN ON for this channel (music from a player, a band or backing tracks).", i18n.lang); HoverHandler { id: musH } }
                                        // TRIM fills what is left of the row and is cut short (…) there: its implicit width used to widen the whole strip column,
                                        // so the DSP badges and this text ran into the next strip ("COMPGATE")
                                        Text { Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.preferredWidth: 1; elide: Text.ElideRight; horizontalAlignment: Text.AlignRight
                                            text: !page.sendView && !(st && st.trimDb !== 0) ? "" : (page.sendView ? i18n.t("TRIM ", i18n.lang) : "") + (st && st.trimDb > 0 ? "+" : "") + (st ? st.trimDb.toFixed(1) : "0.0"); color: st && st.trimDb !== 0 ? Theme.amber : Theme.dim; font.family: Theme.mono; font.pixelSize: 6; MouseArea { anchors.fill: parent; onClicked: { engine.selectedStrip = index; page.sidePanel = true } } } }
                                    // DSP badges: lit when on, click opens the page for this channel
                                    Flow { visible: page.showBadges && !page.simple; Layout.fillWidth: true; spacing: 2
                                        Repeater {
                                            model: [ { k: "gateOn", t: "GATE", p: "gate", c: "#10b981" }, { k: "eqOn", t: "EQ", p: "dsp", c: "#22d3ee" }, { k: "xoverOn", t: "X", p: "dsp", c: "#a78bfa" }, { k: "compOn", t: "COMP", p: "dyn", c: "#fbbf24" }, { k: "limOn", t: "LIM", p: "dsp", c: "#fb923c" }, { k: "delayOn", t: "DLY", p: "delay", c: "#f472b6" }, { k: "polarity", t: "Ø", p: "dsp", c: "#60a5fa" }, { k: "automix", t: "AM", p: "", c: "#22d3ee" } ]
                                            delegate: Rectangle { id: dspB; readonly property color hue: Theme.harm(stripItem.sc);   // one accent for every process: what is on reads at a glance, without a rainbow
                                                    readonly property bool lit: !!(st && st[modelData.k]); implicitWidth: bt.implicitWidth + 9; implicitHeight: 15; radius: 4   // each process its own colour: tinted when off, solid when on
                                                    color: lit ? Qt.rgba(hue.r, hue.g, hue.b, 0.80) : Theme.ov(0.05); border.color: lit ? Qt.rgba(hue.r, hue.g, hue.b, 0.9) : Theme.lineSoft
                                                    gradient: Gradient { GradientStop { position: 0; color: dspB.lit ? Qt.rgba(dspB.hue.r, dspB.hue.g, dspB.hue.b, 0.85) : Theme.ov(0.07) } GradientStop { position: 1; color: dspB.lit ? Qt.rgba(dspB.hue.r, dspB.hue.g, dspB.hue.b, 0.62) : Theme.ov(0.03) } }
                                                Text { id: bt; anchors.centerIn: parent; text: modelData.k === "polarity" && st && st.autoPol ? "ØA" : i18n.t(modelData.t ?? "", i18n.lang); color: dspB.lit ? "#0b0f14" : Theme.ink; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                                                MouseArea { anchors.fill: parent; onClicked: { engine.selectedStrip = index; if (modelData.k === "automix") engine.setAutomix(index, !(st && st.automix), st ? st.amWeight : 1); else page.go(modelData.p) } } }   // AM: this strip in / out of AUTO MIX at once
                                        }
                                    }
                                    Dial { id: pan; visible: page.showPan; Layout.alignment: Qt.AlignHCenter; implicitWidth: 34; implicitHeight: 34; from: -1; to: 1; value: st ? st.pan : 0; onMoved: engine.setPan(index, value)
                                        background: Rectangle { radius: width / 2; color: Theme.deep; border.color: Theme.line }
                                        handle: Rectangle { x: pan.background.x + pan.background.width / 2 - width / 2; y: pan.background.y + 3; width: 4; height: 8; radius: 2; color: Theme.cyan; transform: Rotation { angle: pan.angle; origin.x: 2; origin.y: pan.background.height / 2 - 3 } }
                                        TapHandler { onDoubleTapped: engine.setPan(index, 0) } }   // double-click: back to the centre
                                    // PAN POSITION: where the strip sits, L100 .. C .. R100 (the dial alone did not say how far)
                                    Text { objectName: "panPos"; visible: page.showPan; Layout.alignment: Qt.AlignHCenter; Layout.topMargin: -3
                                        readonly property int p: Math.round((st ? st.pan : 0) * 100)
                                        text: i18n.t("PAN", i18n.lang) + " " + (p === 0 ? "C" : (p < 0 ? "L" + (-p) : "R" + p)); color: p === 0 ? Theme.muted : Theme.cyan; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                                    RowLayout { Layout.fillWidth: true; spacing: 3
                                        MKey { objectName: "stripMute" + index; Layout.fillWidth: true; label: "MUTE"; hue: "#ff4d6d"; on: !!(st && st.mute); half: !!(st && !st.mute && st.effectiveMute); onHit: { engine.selectedStrip = index; engine.setMute(index, !(st && st.mute)) } }
                                        MKey { objectName: "stripSolo" + index; Layout.fillWidth: true; label: "SOLO"; hue: "#fbbf24"; on: !!(st && st.solo); onHit: { engine.selectedStrip = index; engine.setSolo(index, !(st && st.solo)) } } }
                                    // AI: automix (gain sharing between open channels) on this strip, with the gain it applies right now; ⋯ = the strip menu (also right-click)
                                    RowLayout { Layout.fillWidth: true; spacing: 2
                                        Rectangle { visible: mt !== undefined && !!mt.overComp; Layout.fillWidth: true; implicitHeight: 13; radius: 3; color: Qt.rgba(1, 0.3, 0.3, 0.25); border.color: Theme.danger
                                            Text { anchors.centerIn: parent; text: i18n.t("OVER-COMPRESSED", i18n.lang); color: Theme.danger; font.family: Theme.mono; font.pixelSize: 6; font.bold: true }
                                            ToolTip.visible: ocHov.hovered; ToolTip.text: i18n.t("More than 12 dB of compression: click to add DE-SQUASH to this channel", i18n.lang); HoverHandler { id: ocHov }
                                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { const k = engine.addToRack(index, "fx:desquash"); if (k >= 0) plugEd.openFor(index, k, "fx:desquash", "DE-SQUASH"); else page.note = i18n.t("The rack of this channel is full.", i18n.lang) } } }
                                        Rectangle { visible: page.showAi && !page.simple; Layout.fillWidth: true; implicitHeight: 15; radius: 5; color: st && st.automix ? Qt.rgba(Theme.harm(stripItem.sc).r, Theme.harm(stripItem.sc).g, Theme.harm(stripItem.sc).b, 0.45) : Theme.ov(0.05); border.color: st && st.automix ? Theme.harm(stripItem.sc) : Theme.lineSoft
                                            Text { anchors.centerIn: parent; text: st && st.automix ? i18n.t("AI ", i18n.lang) + (mt && mt.amGainDb !== undefined && mt.amGainDb < -0.05 ? mt.amGainDb.toFixed(1) : "0.0") : i18n.t("AI", i18n.lang); color: st && st.automix ? Theme.ink : Theme.muted; font.family: Theme.mono; font.pixelSize: 6; font.bold: true }
                                            Rectangle { anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 1; height: 2; radius: 1; color: Theme.harm(stripItem.sc); visible: st && st.automix; width: Math.max(0, Math.min(1, 1 + (mt && mt.amGainDb !== undefined ? mt.amGainDb : 0) / 30)) * (parent.width - 2) }
                                            MouseArea { anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton; onClicked: function (m) { if (m.button === Qt.RightButton) { engine.selectedStrip = index; page.go("ai") } else engine.setAutomix(index, !(st && st.automix), st ? st.amWeight : 1) } }
                                            ToolTip.visible: aiH.hovered && settings.tooltips; ToolTip.text: i18n.t("AI automix: when on, this channel shares gain with the other AI channels by who is speaking (the bar and number show the gain applied now). Right-click opens AI MIX.", i18n.lang); HoverHandler { id: aiH } }
                                        MKey { objectName: "stripMore" + index; Layout.fillWidth: page.simple; implicitWidth: 22; implicitHeight: page.simple ? 22 : 16; radius: 7; hue: stripItem.sc; on: !!(stripMenuL.item && stripMenuL.item.visible && stripMenuL.item.s === index)
                                            label: page.simple ? "MORE" : ""; glyph: page.simple ? "" : "⋯"; onHit: page.openStripMenu(index)
                                        Connections { target: page; function onStripMenuDemoChanged() { if (index !== 0) return; if (page.stripMenuDemo) { page.openStripMenu(0, 120, 40, stripItem); stripMenuL.item.openFx() } else if (stripMenuL.item) { stripMenuL.item.closeFx(); stripMenuL.item.close() } } }
                                        } }   // the ⋯ button and the AI row end here: the VU meter, the sends and the fader belong to the strip
                                    StripStack { id: stk; objectName: "stripStack" + index; visible: page.lay.stack && page.roomStack; Layout.fillWidth: true; strip: index
                                        plugs: { stripItem.ver; page.stackTick; return visible ? engine.plugins(index).slice(0, 4) : [] }
                                        onPick: function (slot, open, at) { page.stackPick(index, slot, open, at) } }   // THE STACK: slots 1-4 of this channel's plug-in rack
                                    BigVu { objectName: "stripBigVu" + index; visible: vuRoom >= 60; readonly property int vuRoom: Math.min(sizeFor(page.stripViewH), stripCol.room - (stripCol.easyRoom ? 78 : 0) - 8); Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: Math.max(30, Math.min(stripItem.width - 10, 110)); Layout.preferredHeight: Math.max(60, vuRoom); merged: stripItem.width < 90; lDb: mt ? mt.peakDb : -120; vuDb: mt ? mt.vuDb : -120; rmsDb: mt ? mt.rmsDb : -120; clip: mt ? mt.clip : false }   // the big VU above the fader (the thin IN / OUT / GR meters stay left of it)
                                    // SENDS ON STRIPS: 8 mini faders (AUX 1-8 or FX 1-8), each with its PRE/POST switch
                                    RowLayout { visible: page.sendView > 0; Layout.fillHeight: true; Layout.fillWidth: true; spacing: 2
                                    Fader { Layout.fillHeight: true; Layout.preferredWidth: 22; value: st ? st.db : 0; remoteHot: remote.touched(index, remote.pulse); inDb: mt ? mt.inDb : -120; outDb: mt ? mt.peakDb : -120; clip: mt ? mt.clip : false; onMoved: function (db) { engine.setGain(index, db) } }   // the channel fader stays next to its sends
                                    ColumnLayout { Layout.fillHeight: true; Layout.fillWidth: true; spacing: 1
                                        Repeater { model: page.sendView > 0 ? 8 : 0
                                            delegate: RowLayout { Layout.fillWidth: true; spacing: 2
                                                property int bus: (page.sendView - 1) * 8 + index
                                                property var sd: page.sendsTick >= 0 ? engine.send(stripItem.stripIdx, bus) : null
                                                Text { text: (page.sendView === 1 ? "A" : "F") + (index + 1); color: sd && sd.db > -60 ? (page.sendView === 1 ? Theme.emerald : "#a78bfa") : Theme.dim; font.family: Theme.mono; font.pixelSize: 6; font.bold: true; Layout.preferredWidth: 12 }
                                                MSlider { id: sl; Layout.fillWidth: true; implicitHeight: 12; from: -60; to: 10; stepSize: 0.5; value: sd ? sd.db : -60; onMoved: { engine.setSend(stripItem.stripIdx, bus, value, sd ? sd.pre : false); page.sendsTick++ }
                                                    background: Rectangle { x: sl.leftPadding; y: sl.topPadding + sl.availableHeight / 2 - 2; width: sl.availableWidth; height: 4; radius: 2; color: Theme.deep; border.color: Theme.lineSoft
                                                        Rectangle { width: sl.visualPosition * parent.width; height: parent.height; radius: 2; color: page.sendView === 1 ? Theme.emerald : "#a78bfa"; opacity: sd && sd.db > -60 ? 1 : 0.25 } }
                                                    handle: Rectangle { x: sl.leftPadding + sl.visualPosition * (sl.availableWidth - width); y: sl.topPadding + sl.availableHeight / 2 - height / 2; width: 6; height: 10; radius: 2; color: Theme.ink } }
                                                Rectangle { implicitWidth: 14; implicitHeight: 10; radius: 2; color: sd && sd.pre ? Theme.amber : Theme.ov(0.06); Text { anchors.centerIn: parent; text: sd && sd.pre ? i18n.t("PRE", i18n.lang) : i18n.t("PST", i18n.lang); color: sd && sd.pre ? "#000" : Theme.dim; font.family: Theme.mono; font.pixelSize: 5; font.bold: true }
                                                    MouseArea { anchors.fill: parent; onClicked: { engine.setSend(stripItem.stripIdx, bus, sd ? sd.db : -60, !(sd && sd.pre)); page.sendsTick++ } } } } }
                                        Item { Layout.fillHeight: true }   // lets this column take the strip height (a nested layout's maximum is otherwise the sum of its rows)
                                        Text { Layout.alignment: Qt.AlignHCenter; text: page.sendView === 1 ? i18n.t("AUX SENDS", i18n.lang) : i18n.t("FX SENDS", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 5 } } }
                                    // the fader, its meters and the EASY KEYS for everyone (a beginner, anyone who finds dragging hard): LOUDER and QUIETER
                                    // (1 dB a press), 0 (the normal level) and BACK (where the fader was before the last move); each says what it does
                                    RowLayout { id: fadRow; visible: page.sendView === 0; Layout.fillHeight: true; Layout.alignment: Qt.AlignHCenter; spacing: 3
                                        readonly property real db: st ? st.db : 0
                                        property real settled: 0; property real before: 0
                                        Component.onCompleted: { settled = db; before = db }   // the level the strip opens with is the first "before"
                                        onDbChanged: settleT.restart()
                                        Timer { id: settleT; interval: 700; onTriggered: { if (Math.abs(fadRow.db - fadRow.settled) > 0.05) { fadRow.before = fadRow.settled; fadRow.settled = fadRow.db } } }
                                        ColumnLayout { Layout.fillHeight: true; spacing: 3
                                            Item { Layout.fillHeight: true }
                                            // THE CHANNEL KEYS above the easy keys: what a mix needs most, one press each, lit in its own colour when on
                                            MKey { objectName: "side_rec" + stripItem.stripIdx; visible: page.lay.rec; implicitWidth: 34; implicitHeight: 24; label: "REC"; hue: "#ff4d6d"; on: !!(st && st.armed); tip: i18n.t("REC: record this channel when recording starts", i18n.lang); onHit: { engine.selectedStrip = stripItem.stripIdx; engine.setArmed(stripItem.stripIdx, !(st && st.armed)) } }
                                            MKey { objectName: "side_auto" + stripItem.stripIdx; visible: page.lay.auto; implicitWidth: 34; implicitHeight: 24; label: "AUTO"; hue: "#38bdf8"; on: !!(st && st.automix); tip: i18n.t("AUTO MIX: this channel shares the gain with the others (AI MIX)", i18n.lang); onHit: { engine.selectedStrip = stripItem.stripIdx; engine.setAutomix(stripItem.stripIdx, !(st && st.automix), st ? st.amWeight : 1) } }
                                            MKey { objectName: "side_fx" + stripItem.stripIdx; visible: page.lay.fx; implicitWidth: 34; implicitHeight: 24; label: st && st.plugins > 0 ? "FX " + st.plugins : "FX"; hue: "#a78bfa"; on: !!(st && st.plugins > 0); tip: i18n.t("FX: the effects of this channel (plug-in rack)", i18n.lang); onHit: { engine.selectedStrip = stripItem.stripIdx; page.rack = true } }
                                            MKey { objectName: "side_eq" + stripItem.stripIdx; visible: page.lay.eq; implicitWidth: 34; implicitHeight: 24; label: "EQ"; hue: "#4ade80"; on: !!(st && st.eqOn); tip: i18n.t("EQ: open the full equaliser of this channel", i18n.lang); onHit: { engine.selectedStrip = stripItem.stripIdx; page.go("dsp") } }
                                            MKey { objectName: "side_phase" + stripItem.stripIdx; visible: page.lay.phase; implicitWidth: 34; implicitHeight: 24; glyph: "Ø"; hue: "#facc15"; on: !!(st && st.polarity); tip: i18n.t("PHASE: turn this channel round (when two microphones on one source sound thin together)", i18n.lang); onHit: { engine.selectedStrip = stripItem.stripIdx; engine.setPolarity(stripItem.stripIdx, !(st && st.polarity)) } }
                                            Rectangle { visible: page.lay.easy && stripCol.easyRoom && (page.lay.rec || page.lay.auto || page.lay.fx || page.lay.eq || page.lay.phase); Layout.fillWidth: true; Layout.topMargin: 2; Layout.bottomMargin: 2; implicitHeight: 1; color: Theme.line }
                                            Repeater { model: !page.lay.easy || !stripCol.easyRoom ? [] : [["▲", "louder", "Louder: +1 dB"], ["▼", "quieter", "Quieter: -1 dB"], ["0", "zero", "Back to the normal level (0 dB)"], ["↶", "back", "BACK: where this fader was before the last move"]]
                                                delegate: MKey { objectName: "easy_" + modelData[1] + stripItem.stripIdx; implicitWidth: 34; implicitHeight: 24; glyph: modelData[0]; hue: stripItem.sc; tip: i18n.t(modelData[2], i18n.lang)
                                                    can: modelData[1] !== "back" || Math.abs(fadRow.before - fadRow.settled) > 0.05
                                                    onHit: { engine.selectedStrip = stripItem.stripIdx
                                                        // the press itself is the move BACK undoes: the level now becomes "before" at once (the strip's own value arrives a moment later)
                                                        const now = fadRow.settled, to = modelData[1] === "louder" ? Math.min(12, now + 1) : modelData[1] === "quieter" ? Math.max(-90, now - 1) : modelData[1] === "zero" ? 0 : fadRow.before
                                                        settleT.stop(); fadRow.before = now; fadRow.settled = to; engine.setGain(stripItem.stripIdx, to) } } }
                                            Item { Layout.preferredHeight: 4 } }
                                        ColumnLayout { Layout.fillHeight: true; spacing: 0
                                            RowLayout { Layout.fillHeight: true; spacing: 2
                                                MeterBar { Layout.fillHeight: true; Layout.topMargin: 8; implicitWidth: 5; peakDb: mt ? mt.inDb : -120; rmsDb: mt ? mt.inDb : -120; floorDb: -60 }   // input (pre-fader)
                                                MeterBar { Layout.fillHeight: true; Layout.topMargin: 8; implicitWidth: 9; peakDb: mt ? mt.peakDb : -120; rmsDb: mt ? mt.rmsDb : -120; holdDb: mt ? mt.holdDb : -120; clip: mt ? mt.clip : false }   // post-fader
                                                Rectangle { Layout.fillHeight: true; Layout.topMargin: 8; implicitWidth: 4; radius: 2; color: Theme.deep; border.color: Theme.lineSoft   // gain reduction, from the top
                                                    Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 1; height: Math.min(1, Math.max(0, -(mt ? mt.compGrDb : 0) / 24)) * (parent.height - 2); radius: 1; color: Theme.amber } } }
                                            Text { Layout.alignment: Qt.AlignHCenter; text: i18n.t("IN  OUT GR", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 6 } }
                                        Fader { objectName: "stripFader"; showLevels: false; numbers: true; tint: stripItem.sc; Layout.fillHeight: true; readonly property bool riding: !!(st && st.loudRide); value: st ? st.db + (riding && mt ? mt.rideDb : 0) : 0; ghost: riding && mt && Math.abs(mt.rideDb) > 0.05 ? st.db : NaN; badge: !st || !(st.loudRide || st.loudGate) || !mt ? "" : mt.rideGateDb < -0.01 ? "OFF" : mt.rideSusp ? "HOLD" : st.loudRide ? "AUTO" : ""; remoteHot: remote.touched(index, remote.pulse); inDb: mt ? mt.inDb : -120; outDb: mt ? mt.peakDb : -120; clip: mt ? mt.clip : false; onMoved: function (db) { engine.setGain(index, db) } } }
                                    // 1.27: the fader's value in a readout box, wide enough for "-60.0 (-55.0)"
                                    Rectangle { objectName: "stripDb" + index; Layout.fillWidth: true; implicitHeight: 24; radius: Theme.radiusS; color: Theme.deep; border.color: Theme.lineSoft
                                        Text { anchors.centerIn: parent; text: Theme.dbText(st ? st.db : 0) + (st && st.dca > 0 && st.effectiveDb !== st.db ? " (" + Theme.dbText(st.effectiveDb) + ")" : ""); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 12; font.bold: true } }
                                    // groups and sends readout
                                    RowLayout { visible: page.showGroups && !page.simple; Layout.alignment: Qt.AlignHCenter; spacing: 2
                                        Rectangle { visible: st && st.dca > 0; implicitWidth: 22; implicitHeight: 11; radius: 2; color: Qt.rgba(0.984, 0.749, 0.141, 0.2); Text { anchors.centerIn: parent; text: "D" + (st ? st.dca : 0); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 6; font.bold: true } }
                                        Repeater { model: 8; delegate: Rectangle { visible: st && ((st.muteGroups >> index) & 1); implicitWidth: 5; implicitHeight: 5; radius: 2.5; color: Theme.pink } }
                                        Text { visible: st && st.sendsTo.length; text: st && st.sendsTo.length ? "→" + st.sendsTo.join("") : ""; color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 6 }
                                        Rectangle { visible: st && st.plugins > 0; implicitWidth: 24; implicitHeight: 11; radius: 2; color: Qt.rgba(0.6, 0.4, 1, 0.25); Text { anchors.centerIn: parent; text: i18n.t("FX ", i18n.lang) + (st ? st.plugins : 0); color: "#a78bfa"; font.family: Theme.mono; font.pixelSize: 6; font.bold: true } MouseArea { anchors.fill: parent; onClicked: { engine.selectedStrip = index; page.rack = true } } } }
                                }
                                } } }
                            }
                        }
                        Repeater {   // DCA GROUP CHANNELS: each group in use is a strip of its own, after the inputs and before the master
                            model: engine.dcaState
                            delegate: DcaStrip { d: modelData; tick: page.tick; readonly property bool used: modelData.count > 0 && !modelData.locked; visible: used; width: used ? 96 : 0; height: strips.height; onAssign: function (g) { dcaPanels.openAssign(g, -1) } }
                        }
                    }
                }
            }
            // the selected channel's whole chain, editable
            Rectangle {
                visible: page.sidePanel
                objectName: "channelOverview"; Layout.preferredWidth: 236; Layout.fillHeight: true; radius: 6; color: Theme.cardSolid; border.color: Theme.line
                Flickable {
                    id: sideFlick; anchors.fill: parent; anchors.margins: 8; contentWidth: width; contentHeight: side.implicitHeight; clip: true
                    flickableDirection: Flickable.VerticalFlick
                    ColumnLayout {
                        id: side; width: sideFlick.width; spacing: 6   // the panel's width, not the content's: long help text wraps instead of widening the column
                        // THE CHANNEL: its number, large, and its name on its own colour
                        Rectangle { Layout.fillWidth: true; implicitHeight: 34; radius: 4; color: Theme.stripColors[page.selSt ? page.selSt.color : 0]
                            Rectangle { x: 3; y: 3; width: 30; height: 28; radius: 3; color: "#0b0f14"; Text { anchors.centerIn: parent; text: page.sel + 1; color: "#ffffff"; font.family: Theme.mono; font.pixelSize: 15; font.bold: true } }
                            Text { anchors.left: parent.left; anchors.leftMargin: 40; anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter; text: page.selSt ? page.selSt.name : ""; color: "#0b0f14"; font.family: Theme.sans; font.pixelSize: 13; font.bold: true; elide: Text.ElideRight } }
                        // LEVEL: the selected channel on a VU needle (0 VU = the reference chosen on the bar), its peak lamp, and the figures beside it
                        SectHead { title: "LEVEL" }
                        RowLayout { Layout.fillWidth: true; spacing: 8
                            readonly property var m: visible ? (page.tick, engine.meterAt(page.sel)) : undefined
                            VuMeter { objectName: "channelVu"; Layout.preferredWidth: 128; Layout.preferredHeight: 70; vuDb: parent.m ? parent.m.vuDb : -120; refDb: engine.vuRefDb; peakLamp: parent.m ? !!parent.m.clip : false; label: i18n.t("VU", i18n.lang) }
                            ColumnLayout { Layout.fillWidth: true; spacing: 3
                                Repeater { model: [["PEAK", "peakDb", Theme.amber], ["IN", "inDb", Theme.cyan], ["FADER", "", Theme.ink]]
                                    delegate: RowLayout { Layout.fillWidth: true; spacing: 4
                                        Text { text: i18n.t(modelData[0], i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7; font.bold: true; Layout.preferredWidth: 30 }
                                        Text { Layout.fillWidth: true; horizontalAlignment: Text.AlignRight; color: modelData[2]; font.family: Theme.mono; font.pixelSize: 10; font.bold: true
                                            text: { const mm = parent.parent.parent.m; const v = modelData[1] === "" ? (page.selSt ? page.selSt.db : 0) : (mm && mm[modelData[1]] !== undefined ? mm[modelData[1]] : -120); return Theme.dbText(v) } } } } } }
                        SectHead { title: "INPUT" }
                        Text { text: i18n.t("COLOUR", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
                        RowLayout { spacing: 4; Repeater { model: 8; delegate: Rectangle { implicitWidth: 20; implicitHeight: 14; radius: 3; color: Theme.stripColors[index]; border.color: page.selSt && page.selSt.color === index ? Theme.ink : "transparent"; border.width: 2; MouseArea { anchors.fill: parent; onClicked: engine.setColor(page.sel, index) } } } }
                        RowLayout { Layout.fillWidth: true
                            Text { text: i18n.t("INPUT TRIM", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
                            MSlider { Layout.fillWidth: true; Layout.minimumWidth: 40; implicitWidth: 60; from: -24; to: 24; stepSize: 0.5; value: page.selSt ? page.selSt.trimDb : 0; onMoved: engine.setTrim(page.sel, value) }
                            Text { text: (page.selSt && page.selSt.trimDb > 0 ? "+" : "") + (page.selSt ? page.selSt.trimDb.toFixed(1) : "0.0") + i18n.t(" dB", i18n.lang); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 7; Layout.preferredWidth: 40 }
                            Rectangle { implicitWidth: 16; implicitHeight: 14; radius: 2; color: Theme.ov(0.08); Text { anchors.centerIn: parent; text: "0"; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 7 } MouseArea { anchors.fill: parent; onClicked: engine.setTrim(page.sel, 0) } } }
                        MoreText { text: i18n.t("Gain staging before the gate / EQ / compressor and the IN meter: bring a quiet source up or a hot one down here, keep the fader near 0 dB.", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 6; wrapMode: Text.WordWrap; Layout.fillWidth: true; Layout.maximumWidth: sideFlick.width }
                        SectHead { title: "DYNAMICS" }
                        // gate
                        RowLayout { Layout.fillWidth: true
                            Rectangle { id: gb106; implicitWidth: Math.max(44, children[0].implicitWidth + 12); implicitHeight: 18; radius: 7; color: page.selCh.gateOn ? Theme.pink : Theme.ov(0.08); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb106.color) } GradientStop { position: 1; color: Theme.btnBottom(gb106.color) } } Text { anchors.centerIn: parent; text: i18n.t("GATE", i18n.lang); color: page.selCh.gateOn ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } MouseArea { anchors.fill: parent; onClicked: engine.setGate(page.sel, !page.selCh.gateOn, page.selCh.gateThresholdDb, page.selCh.gateRangeDb, page.selCh.gateAttackMs, page.selCh.gateHoldMs, page.selCh.gateReleaseMs) } }
                            Text { text: i18n.t("THR ", i18n.lang) + Theme.dbText(page.selCh.gateThresholdDb === undefined ? -50 : page.selCh.gateThresholdDb); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 7 } Item { Layout.fillWidth: true }
                            Text { text: i18n.t("OPEN ›", i18n.lang); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 7; Layout.preferredWidth: 34; MouseArea { anchors.fill: parent; onClicked: page.go("gate") } } }
                        MSlider { Layout.fillWidth: true; from: -90; to: 0; value: page.selCh.gateThresholdDb === undefined ? -50 : page.selCh.gateThresholdDb; onMoved: engine.setGate(page.sel, page.selCh.gateOn, value, page.selCh.gateRangeDb, page.selCh.gateAttackMs, page.selCh.gateHoldMs, page.selCh.gateReleaseMs) }
                        // compressor
                        RowLayout { Layout.fillWidth: true
                            Rectangle { id: gb107; implicitWidth: Math.max(44, children[0].implicitWidth + 12); implicitHeight: 18; radius: 7; color: page.selCh.compOn ? Theme.emerald : Theme.ov(0.08); gradient: Gradient { GradientStop { position: 0; color: Theme.btnTop(gb107.color) } GradientStop { position: 1; color: Theme.btnBottom(gb107.color) } } Text { anchors.centerIn: parent; text: i18n.t("COMP", i18n.lang); color: page.selCh.compOn ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } MouseArea { anchors.fill: parent; onClicked: engine.setCompressor(page.sel, !page.selCh.compOn, page.selCh.compThresholdDb, page.selCh.compRatio, page.selCh.compKneeDb, page.selCh.compAttackMs, page.selCh.compReleaseMs, page.selCh.compMakeupDb) } }
                            Text { text: i18n.t("THR ", i18n.lang) + Theme.dbText(page.selCh.compThresholdDb === undefined ? -20 : page.selCh.compThresholdDb) + "  " + Number(page.selCh.compRatio || 4).toFixed(1) + ":1"; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 7 } Item { Layout.fillWidth: true }
                            Text { text: i18n.t("OPEN ›", i18n.lang); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 7; Layout.preferredWidth: 34; MouseArea { anchors.fill: parent; onClicked: page.go("dyn") } } }
                        MSlider { Layout.fillWidth: true; from: -60; to: 0; value: page.selCh.compThresholdDb === undefined ? -20 : page.selCh.compThresholdDb; onMoved: engine.setCompressor(page.sel, page.selCh.compOn, value, page.selCh.compRatio, page.selCh.compKneeDb, page.selCh.compAttackMs, page.selCh.compReleaseMs, page.selCh.compMakeupDb) }
                        // tone: the curve of the 3-band EQ on a grid (click: the full equaliser)
                        SectHead { title: "EQ"; link: "dsp" }
                        Rectangle { objectName: "eqCurve"; Layout.fillWidth: true; implicitHeight: 86; radius: 3; color: Theme.dark ? Theme.deep : "#ffffff"; border.color: Theme.line
                            readonly property var eq: (page.selSt, engine.channelEq(page.sel))
                            property string drawn: ""   // the curve is redrawn only when the EQ itself changed (any strip change used to repaint it: a fader move repainted the curve)
                            onEqChanged: { const k = JSON.stringify(eq); if (k !== drawn) { drawn = k; curve.requestPaint() } }
                            Canvas { id: curve; anchors.fill: parent; anchors.margins: 1
                                // the three bands as the strip's EQ has them: a low shelf at 100 Hz, a bell at FREQ, a high shelf at 10 kHz (a drawing of the curve, ±15 dB)
                                onPaint: { const c = getContext("2d"), w = width, h = height, e = parent.eq || {}, on = !!e.on; c.reset()
                                    const fx = f => Math.log(f / 20) / Math.log(1000) * w, gy = g => h / 2 - g / 18 * (h / 2)
                                    c.lineWidth = 1; c.strokeStyle = Theme.dark ? "rgba(255,255,255,0.10)" : "rgba(0,0,0,0.10)"
                                    for (const f of [50, 100, 200, 500, 1000, 2000, 5000, 10000]) { c.beginPath(); c.moveTo(fx(f), 0); c.lineTo(fx(f), h); c.stroke() }
                                    for (const g of [-12, -6, 6, 12]) { c.beginPath(); c.moveTo(0, gy(g)); c.lineTo(w, gy(g)); c.stroke() }
                                    c.strokeStyle = Theme.dark ? "rgba(255,255,255,0.30)" : "rgba(0,0,0,0.30)"; c.beginPath(); c.moveTo(0, h / 2); c.lineTo(w, h / 2); c.stroke()
                                    const lo = e.low || 0, mid = e.mid || 0, hi = e.high || 0, f0 = e.midFreq || 1000
                                    const gain = f => lo / (1 + Math.pow(f / 100, 2)) + hi / (1 + Math.pow(10000 / f, 2)) + mid * Math.exp(-Math.pow(Math.log(f / f0) / Math.log(2), 2) / 1.6)
                                    c.lineWidth = 2; c.strokeStyle = on ? "#4ade80" : (Theme.dark ? "rgba(255,255,255,0.35)" : "rgba(0,0,0,0.35)"); c.beginPath()
                                    for (let x = 0; x <= w; x += 2) { const f = 20 * Math.pow(1000, x / w), y = gy(on ? gain(f) : 0); if (x === 0) c.moveTo(x, y); else c.lineTo(x, y) } c.stroke()
                                    if (on) for (const [f, col] of [[100, "#fb7185"], [f0, "#4ade80"], [10000, "#38bdf8"]]) { c.fillStyle = col; c.beginPath(); c.arc(fx(f), gy(gain(f)), 3.5, 0, 2 * Math.PI); c.fill() } }
                                Component.onCompleted: requestPaint(); onWidthChanged: requestPaint() }
                            Text { anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 3; text: "20"; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 6 }
                            Text { anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 3; text: "20k"; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 6 }
                            Text { anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 3; text: parent.eq && parent.eq.on ? i18n.t("EQ ON", i18n.lang) : i18n.t("EQ OFF", i18n.lang); color: parent.eq && parent.eq.on ? "#4ade80" : Theme.dim; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: page.go("dsp") } }
                        SectHead { title: "SENDS"; link: "bus" }
                        // sends
                        Repeater { model: engine.busState; delegate: RowLayout { Layout.fillWidth: true; spacing: 4
                            property var sd: engine.send(page.sel, index)
                            function reread() { const n = engine.send(page.sel, index); if (!sd || !n || n.db !== sd.db || n.pre !== sd.pre) sd = n }   // a new value only when the send changed
                            Connections { target: engine; enabled: page.visible; function onStripsChanged() { reread() } function onSelectedStripChanged() { reread() } }
                            Connections { target: page; function onSendsTickChanged() { reread() } }
                            Text { text: i18n.t(modelData.name ?? "", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 7; Layout.preferredWidth: 36; elide: Text.ElideRight }
                            MSlider { Layout.fillWidth: true; Layout.minimumWidth: 40; implicitWidth: 60; from: -60; to: 10; value: sd ? sd.db : -60; onMoved: engine.setSend(page.sel, index, value, sd ? sd.pre : false) }
                            Rectangle { implicitWidth: 30; Layout.minimumWidth: 30; implicitHeight: 14; radius: 2; color: sd && sd.pre ? Theme.cyan : Theme.ov(0.08); Text { anchors.centerIn: parent; text: sd && sd.pre ? i18n.t("PRE", i18n.lang) : i18n.t("POST", i18n.lang); color: sd && sd.pre ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 6; font.bold: true } MouseArea { anchors.fill: parent; onClicked: engine.setSend(page.sel, index, sd ? sd.db : -60, !(sd && sd.pre)) } } } }
                        SectHead { title: "GROUPS" }
                        // dca
                        RowLayout { Layout.fillWidth: true; spacing: 2; Text { text: i18n.t("DCA", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7; Layout.rightMargin: 2 }
                            Repeater { model: 9; delegate: Rectangle { implicitWidth: 18; Layout.fillWidth: true; Layout.maximumWidth: 20; implicitHeight: 14; radius: 2; color: page.selSt && page.selSt.dca === index ? Theme.amber : Theme.ov(0.08); Text { anchors.centerIn: parent; text: index === 0 ? "-" : index; color: page.selSt && page.selSt.dca === index ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } MouseArea { anchors.fill: parent; onClicked: engine.setDca(page.sel, index) } } } }
                    }
                }
            }
            // MASTER and MONITOR: two console modules. Each: a glow in its colour, a header with a live lamp, a display, rounded keys, the
            // fader with its meters and pill readouts. Every control and objectName of the earlier panels is kept.
            ModPanel {
                id: masterMod
                Layout.preferredWidth: 140; Layout.fillHeight: true; tint: Theme.orange
                readonly property real lufs: engine.telv("shortTerm", page.tick) === undefined ? -120 : engine.telv("shortTerm", page.tick)
                readonly property var lim: { page.sTick; return engine.masterLimiter() }
                RowLayout { Layout.fillWidth: true; spacing: 6
                    Lamp { tint: engine.masterMuted || engine.masterDb <= -60 ? Theme.danger : Theme.emerald; lit: engine.running }
                    Text { text: i18n.t("MASTER", i18n.lang); color: Theme.orange; font.family: Theme.mono; font.pixelSize: 12; font.bold: true; font.letterSpacing: 3 }
                    Item { Layout.fillWidth: true }
                    Text { text: "L R"; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } }
                // the display: loudness big, the fader level under it
                Rectangle { Layout.fillWidth: true; implicitHeight: 44; radius: 9; color: Theme.deep; border.color: Qt.rgba(0.235, 0.784, 0.859, 0.35)
                    Column { anchors.centerIn: parent; spacing: 0
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: (masterMod.lufs <= -119 ? "—" : masterMod.lufs.toFixed(1)); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 18; font.bold: true }
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: i18n.t("LUFS SHORT-TERM", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 6; font.letterSpacing: 1 } } }
                // GAIN MODE on: the Windows volume trims the master; shown here so the level heard is never a surprise
                Text { objectName: "winTrimLine"; visible: engine.windowsGainMode && engine.windowsVolume >= 0; Layout.alignment: Qt.AlignHCenter
                    text: "WIN " + engine.windowsVolume + "% · " + (engine.windowsTrimDb <= -119 ? "OFF" : engine.windowsTrimDb === 0 ? "0 dB" : engine.windowsTrimDb.toFixed(1) + " dB"); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                VuMeter { objectName: "masterVu"; visible: page.lay.masterVu; Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 122; Layout.preferredHeight: 66; vuDb: engine.telv("masterVuDb", page.tick) === undefined ? -120 : engine.telv("masterVuDb", page.tick); refDb: engine.vuRefDb; peakLamp: engine.telv("masterClip", page.tick) === true; label: i18n.t("VU  MASTER", i18n.lang) }
                GridLayout { Layout.fillWidth: true; columns: 2; columnSpacing: 5; rowSpacing: 5
                    ModKey { objectName: "masterEqBtn"; Layout.fillWidth: true; label: "RTA EQ"; tint: Theme.orange; lit: engine.mastering().eqOn; onClicked: page.go("rtaeq") }                       // RTA EQ: the main (master) equaliser
                    ModKey { objectName: "enhancerBtn"; Layout.fillWidth: true; label: "ENHANCE"; tint: Theme.emerald; lit: engine.mastering().on; onClicked: page.Window.window.openEnhancer() }   // AMFB VOLUME ENHANCER
                    ModKey { objectName: "masterMuteBtn"; Layout.fillWidth: true; label: "MUTE"; tint: Theme.danger; litText: "#fff"; lit: engine.masterMuted; onClicked: engine.masterMuted = !engine.masterMuted }
                    ModKey { objectName: "analyzerBtn"; Layout.fillWidth: true; label: "ANALYZER"; tint: Theme.cyan; onClicked: page.Window.window.openAnalyzer() } }   // AMFB MASTER ANALYZER
                BigVu { objectName: "masterBigVu"; vuDb: engine.telv("masterVuDb", page.tick) ?? -120; Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 100; Layout.preferredHeight: 90; lDb: engine.telv("masterLDb", page.tick) ?? -120; rDb: engine.telv("masterRDb", page.tick) ?? -120; rmsDb: engine.telv("masterRmsDb", page.tick) ?? -120; clip: !!engine.telv("masterClip", page.tick) }
                RowLayout { Layout.fillHeight: true; Layout.alignment: Qt.AlignHCenter; spacing: 4
                    Fader { badge: "L"; showLevels: false; Layout.fillHeight: true; value: engine.masterDb; remoteHot: remote.touched(-1, remote.pulse); inDb: engine.telv("masterLDb", page.tick) === undefined ? -120 : engine.telv("masterLDb", page.tick); outDb: engine.telv("masterPeakDb", page.tick) === undefined ? -120 : engine.telv("masterPeakDb", page.tick); clip: engine.telv("masterClip", page.tick) === true; onMoved: function (db) { engine.setMaster(db) } }
                    MeterBar { Layout.fillHeight: true; Layout.topMargin: 8; implicitWidth: 10; peakDb: engine.telv("masterLDb", page.tick); rmsDb: engine.telv("masterRmsDb", page.tick); clip: engine.telv("masterClip", page.tick) }
                    MeterBar { Layout.fillHeight: true; Layout.topMargin: 8; implicitWidth: 10; peakDb: engine.telv("masterRDb", page.tick); rmsDb: engine.telv("masterRmsDb", page.tick); clip: engine.telv("masterClip", page.tick) }
                    Fader { badge: "R"; showLevels: false; Layout.fillHeight: true; value: engine.masterDb; remoteHot: remote.touched(-1, remote.pulse); inDb: engine.telv("masterRDb", page.tick) === undefined ? -120 : engine.telv("masterRDb", page.tick); outDb: engine.telv("masterPeakDb", page.tick) === undefined ? -120 : engine.telv("masterPeakDb", page.tick); clip: engine.telv("masterClip", page.tick) === true; onMoved: function (db) { engine.setMaster(db) } } }
                ReadPill { tint: Theme.amber; text: Theme.dbText(engine.masterDb) + i18n.t(" dB", i18n.lang) }
                ReadPill { tint: masterMod.lim.on ? Theme.emerald : Theme.amber; text: masterMod.lim.on ? i18n.t("LIMIT ", i18n.lang) + Number(masterMod.lim.ceiling).toFixed(1) + i18n.t(" dBFS", i18n.lang) : i18n.t("LIMITER OFF", i18n.lang) }
                Rectangle { Layout.fillWidth: true; implicitHeight: 18; radius: 9; visible: engine.windowsSoundAvailable && (engine.windowsMuted || engine.masterDb <= -60); color: Qt.rgba(1, 0.165, 0.373, 0.18); border.color: Theme.danger   // -inf = everything off, Windows' own sound included
                    Text { anchors.centerIn: parent; text: engine.windowsMuted ? i18n.t("ALL OFF · WINDOWS MUTED", i18n.lang) : i18n.t("MASTER OFF", i18n.lang); color: Theme.danger; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } }
                // CLEAR CLIPS: one click puts out every clip lamp (strips, buses, master). It lights red while a lamp is latched, so it is plain there is something to clear.
                ModKey { objectName: "clearClipsBtn"; Layout.fillWidth: true; implicitHeight: 20; label: "CLEAR CLIPS"; readonly property bool hot: engine.telv("masterClip", page.tick) === true || (page.tick, engine.clippedStrips() + engine.clippedBuses() > 0)
                    tint: hot ? Theme.danger : Theme.muted; lit: hot; litText: "#fff"; onClicked: engine.clearClips() }
            }
            // MONITOR: the control room. What the speakers / headphones get after the master meters: a source (master or a bus), level, DIM, MONO, MUTE.
            // The master mix and its meters are not touched: muting the monitor does not mute the show.
            ModPanel {
                visible: page.monitorPanel
                objectName: "monitorStrip"
                Layout.preferredWidth: 150; Layout.fillHeight: true; tint: Theme.emerald
                RowLayout { Layout.fillWidth: true; spacing: 6
                    Lamp { tint: page.mon.mute ? Theme.danger : Theme.emerald; lit: engine.running }
                    Text { text: i18n.t("MONITOR", i18n.lang); color: Theme.emerald; font.family: Theme.mono; font.pixelSize: 12; font.bold: true; font.letterSpacing: 2 }
                    Item { Layout.fillWidth: true }
                    Text { text: "◖◗"; font.pixelSize: 12 } }
                Text { Layout.fillWidth: true; elide: Text.ElideRight; text: page.mon.dual ? i18n.t("CONTROL ROOM · SOURCE A", i18n.lang) : i18n.t("CONTROL ROOM · SOURCE", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 6; font.letterSpacing: 1 }
                GridLayout { Layout.fillWidth: true; columns: 4; columnSpacing: 3; rowSpacing: 3
                    Repeater { model: 9
                        delegate: Rectangle { Layout.columnSpan: index === 0 ? 4 : 1; Layout.fillWidth: true; implicitHeight: 18; radius: 9
                            readonly property bool lit: page.mon.source === index
                            color: lit ? Theme.emerald : Theme.ov(0.07); border.color: lit ? Qt.lighter(Theme.emerald, 1.3) : Qt.rgba(0.063, 0.725, 0.506, 0.35)
                            Text { anchors.centerIn: parent; text: index === 0 ? i18n.t("MASTER", i18n.lang) : "B" + index; color: parent.lit ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: engine.setMonitor(index, page.mon.db, page.mon.dim, page.mon.mono, page.mon.mute) } } } }
                // DUAL LISTEN: the control room hears A (above) and B together, with a blend and an A / B switch. The show is not affected.
                ModKey { objectName: "monDualBtn"; Layout.fillWidth: true; implicitHeight: 20; label: "DUAL LISTEN"; tint: Theme.cyan; lit: page.mon.dual === true
                    onClicked: engine.setMonitorDual(!page.mon.dual, page.mon.sourceB === undefined ? 1 : page.mon.sourceB, page.mon.blend === undefined ? 0.5 : page.mon.blend, 0) }
                ColumnLayout { visible: page.mon.dual === true; Layout.fillWidth: true; spacing: 3
                    Text { Layout.fillWidth: true; elide: Text.ElideRight; text: i18n.t("SOURCE B", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 6; font.letterSpacing: 1 }
                    GridLayout { Layout.fillWidth: true; columns: 5; columnSpacing: 2; rowSpacing: 2
                        Repeater { model: 9
                            delegate: Rectangle { Layout.fillWidth: true; implicitHeight: 15; radius: 7
                                readonly property bool lit: page.mon.sourceB === index
                                color: lit ? Theme.cyan : Theme.ov(0.07); border.color: lit ? Qt.lighter(Theme.cyan, 1.3) : Qt.rgba(0.13, 0.83, 0.93, 0.3)
                                Text { anchors.centerIn: parent; text: index === 0 ? i18n.t("M", i18n.lang) : "B" + index; color: parent.lit ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 6; font.bold: true }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: engine.setMonitorDual(true, index, page.mon.blend, page.mon.listen) } } } }
                    // A / A+B / B: the A/B switch (A+B = the blend)
                    Rectangle { Layout.fillWidth: true; implicitHeight: 20; radius: 10; color: Theme.ov(0.05); border.color: Theme.lineSoft
                        RowLayout { anchors.fill: parent; anchors.margins: 2; spacing: 2
                            Repeater { model: [{ l: 1, t: "A" }, { l: 0, t: "A+B" }, { l: 2, t: "B" }]
                                delegate: Rectangle { objectName: "monListen" + modelData.l; Layout.fillWidth: true; Layout.fillHeight: true; radius: 8
                                    readonly property bool lit: page.mon.listen === modelData.l
                                    color: lit ? Theme.cyan : "transparent"
                                    Text { anchors.centerIn: parent; text: i18n.t(modelData.t, i18n.lang); color: parent.lit ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: engine.setMonitorDual(true, page.mon.sourceB, page.mon.blend, modelData.l) } } } } }
                    RowLayout { Layout.fillWidth: true; spacing: 3; opacity: page.mon.listen === 0 ? 1 : 0.45
                        Text { text: "A"; color: Theme.emerald; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                        MSlider { id: monBlend; objectName: "monBlend"; Layout.fillWidth: true; tint: Theme.cyan; from: 0; to: 1; stepSize: 0.05; value: page.mon.blend === undefined ? 0.5 : page.mon.blend; enabled: page.mon.listen === 0
                            onMoved: engine.setMonitorDual(true, page.mon.sourceB, value, 0)
                            ToolTip.visible: hovered && settings.tooltips; ToolTip.text: i18n.t("BLEND: how much of A and B the control room hears (equal loudness)", i18n.lang) }
                        Text { text: "B"; color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 7; font.bold: true } }
                    // AI EQ AUTO: under DUAL LISTEN the monitor EQ listens to the two sources and corrects itself (control room only)
                    Rectangle { objectName: "monAiEq"; Layout.fillWidth: true; implicitHeight: 20; radius: 10; color: page.mon.aiEq ? Qt.rgba(0.96, 0.62, 0.04, 0.16) : Theme.ov(0.05); border.color: page.mon.aiEq ? Theme.amber : Theme.lineSoft
                        RowLayout { anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 2; spacing: 3
                            Lamp { tint: Theme.amber; lit: page.mon.aiEq === true }
                            Text { Layout.fillWidth: true; elide: Text.ElideRight; text: i18n.t("AI EQ AUTO", i18n.lang) + (page.mon.aiEq && page.mon.eqFilters ? " · " + page.mon.eqFilters.length : ""); color: page.mon.aiEq ? Theme.amber : Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                            Rectangle { objectName: "monAiEqOn"; implicitWidth: 22; Layout.fillHeight: true; Layout.topMargin: 2; Layout.bottomMargin: 2; radius: 6; color: page.mon.aiEq ? Theme.amber : Theme.ov(0.08)
                                Text { anchors.centerIn: parent; text: page.mon.aiEq ? i18n.t("ON", i18n.lang) : i18n.t("OFF", i18n.lang); color: page.mon.aiEq ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 6; font.bold: true }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: engine.setMonitorAiEq(!page.mon.aiEq) } }
                            Rectangle { objectName: "monAiEqReset"; implicitWidth: 18; Layout.fillHeight: true; Layout.topMargin: 2; Layout.bottomMargin: 2; radius: 6; color: Theme.ov(0.08); opacity: page.mon.aiEq ? 1 : 0.4
                                Text { anchors.centerIn: parent; text: "↺"; color: Theme.ink; font.pixelSize: 9 }
                                MouseArea { anchors.fill: parent; enabled: page.mon.aiEq === true; cursorShape: Qt.PointingHandCursor; onClicked: engine.resetMonitorAiEq() }
                                ToolTip.visible: rstH.hovered && settings.tooltips; ToolTip.text: i18n.t("RESET: the AI EQ back to flat; it learns again", i18n.lang); HoverHandler { id: rstH } } }
                        ToolTip.visible: aiH.hovered && settings.tooltips; ToolTip.text: i18n.t("AI EQ AUTO: the control room's EQ measures what you listen to and corrects it. The show is not affected; off puts the previous EQ back.", i18n.lang); HoverHandler { id: aiH } } }
                // the fader and its two meters on one scale: 0 dBFS on the meters sits on the fader's 0 dB mark, -60 at the fader's floor
                BigVu { objectName: "monBigVu"; Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 100; Layout.preferredHeight: 90; lDb: engine.telv("monitorLDb", page.tick) ?? -120; rDb: engine.telv("monitorRDb", page.tick) ?? -120 }
                RowLayout { Layout.fillHeight: true; Layout.preferredHeight: 80; Layout.minimumHeight: 80; Layout.alignment: Qt.AlignHCenter; spacing: 6
                    Fader { id: monFader; objectName: "monFader"; showLevels: false; Layout.fillHeight: true; Layout.preferredHeight: 80; Layout.minimumHeight: 80; value: page.mon.db; outDb: engine.telv("monitorLDb", page.tick) === undefined ? -120 : Math.max(engine.telv("monitorLDb", page.tick), engine.telv("monitorRDb", page.tick)); onMoved: function (db) { engine.setMonitor(page.mon.source, db, page.mon.dim, page.mon.mono, page.mon.mute) } }
                    MeterBar { Layout.fillHeight: true; Layout.preferredHeight: 40; Layout.minimumHeight: 0; Layout.topMargin: monFader.pos(0) + 20; Layout.bottomMargin: 20; implicitWidth: 9; peakDb: engine.telv("monitorLDb", page.tick) === undefined ? -120 : engine.telv("monitorLDb", page.tick); rmsDb: -120 }
                    MeterBar { Layout.fillHeight: true; Layout.preferredHeight: 40; Layout.minimumHeight: 0; Layout.topMargin: monFader.pos(0) + 20; Layout.bottomMargin: 20; implicitWidth: 9; peakDb: engine.telv("monitorRDb", page.tick) === undefined ? -120 : engine.telv("monitorRDb", page.tick); rmsDb: -120 } }
                ReadPill { objectName: "monReadout"; tint: Theme.amber; text: (page.mon.db <= -59.95 ? "-∞" : Theme.dbText(page.mon.db)) + i18n.t(" dB", i18n.lang) + (page.mon.dim ? i18n.t(" · DIM", i18n.lang) : "") }
                // DIM / MONO / SYNC: one segmented row
                Rectangle { Layout.fillWidth: true; implicitHeight: 24; radius: 12; color: Theme.ov(0.05); border.color: Theme.lineSoft
                    RowLayout { anchors.fill: parent; anchors.margins: 2; spacing: 2
                        Repeater { model: [{ k: "dim", t: "DIM", c: Theme.amber }, { k: "mono", t: "MONO", c: Theme.cyan }, { k: "sync", t: "SYNC", c: Theme.emerald }]
                            delegate: Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 10
                                readonly property bool lit: modelData.k === "dim" ? page.mon.dim : modelData.k === "mono" ? page.mon.mono : page.mon.sync
                                color: lit ? modelData.c : "transparent"
                                Text { anchors.centerIn: parent; text: i18n.t(modelData.t, i18n.lang); color: parent.lit ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    onClicked: { if (modelData.k === "dim") engine.setMonitor(page.mon.source, page.mon.db, !page.mon.dim, page.mon.mono, page.mon.mute); else if (modelData.k === "mono") engine.setMonitor(page.mon.source, page.mon.db, page.mon.dim, !page.mon.mono, page.mon.mute); else engine.setMonitorSync(!page.mon.sync) } }
                                ToolTip.visible: modelData.k === "sync" && segH.hovered; ToolTip.text: i18n.t("SYNC: the master fader and the monitor fader move together", i18n.lang); HoverHandler { id: segH } } } } }
                ModKey { Layout.fillWidth: true; implicitHeight: 28; label: page.mon.mute ? "MONITOR MUTED" : "MUTE"; tint: Theme.danger; litText: "#fff"; lit: page.mon.mute; onClicked: engine.setMonitor(page.mon.source, page.mon.db, page.mon.dim, page.mon.mono, !page.mon.mute) }
                Text { Layout.fillWidth: true; text: i18n.t("After the master meters: the show is not affected", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 6; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter }
            }
            // 1.27 MONITOR DESK: the right-hand column (about 18 % of the page): listening keys, PHONES, TALKBACK, CLR SOLO, the master strip
            MonitorDesk { visible: page.monitorShown; Layout.fillHeight: true; Layout.preferredWidth: 232; Layout.minimumWidth: 232; Layout.maximumWidth: 232; tick: page.tick }   // a fixed column: never sized from the page
        }
    }
}
