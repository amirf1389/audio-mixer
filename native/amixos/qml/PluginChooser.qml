// THE RACK'S CHOOSER: what goes into a slot of a channel's plug-in rack, as a proper selection instead of one long menu.
// Left: the kinds (ALL, the channel's own stages, the AmF X1 effects by kind, the VST plug-ins found on this computer), each with how
// many it holds. Right: the choices of that kind as cards, two or three across. FIND on top searches every kind at once by name or maker.
// One click puts the choice into the slot and closes. Below: Pro-Q, RESCAN, and (for a slot that holds something) BYPASS and CLEAR.
// Esc or a click outside closes it. The caller sets `strip` and `slot`, then open().
import QtQuick
import AmixOS   // this module: brings the Theme singleton (a plain directory import would see Theme as an ordinary type)
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: pc
    objectName: "pluginChooser"
    property int strip: 0
    property int slot: 0
    property string kindNow: "ALL"
    property string filter: ""
    // which AmF X1 effect belongs to which kind (the same table as the mixer's right-click effect list; an effect in neither is OTHER)
    property var groups: ({ "EQ / TONE": ["dyneq", "dualeq", "automiceq", "mseq", "isoeq", "wshape", "exciter", "subsynth"], "DYNAMICS": ["opto", "glue", "multiband", "maximizer", "transient", "deesser", "desquash", "peakremover", "barrier", "rider", "clean", "antifeedback", "dehiss"],
        "SATURATION / AMPS": ["analog", "drive", "tubeamp", "preamp", "postamp", "regulator", "protect", "tape", "convclip", "crusher"], "MODULATION": ["chorus", "flanger", "phaser", "tremolo", "wah", "mod", "autopan", "pitch", "doubler"],
        "SPACE / DELAY": ["reverb", "hall", "room", "delay", "syncdelay", "pingpong"], "SPATIAL / UTILITY": ["cinema", "iamfelement", "iamfrender", "imager", "dynwidener", "sampler"], "I/O FRAME": ["aec", "hybrid", "logic"] })
    readonly property var groupOrder: ["SPACE / DELAY", "DYNAMICS", "EQ / TONE", "SATURATION / AMPS", "MODULATION", "SPATIAL / UTILITY", "I/O FRAME", "OTHER"]
    signal picked(string kind, string name, bool builtIn)   // after the choice is in the slot (the caller opens its editor)
    signal proQ()
    readonly property var all: { engine.vstCount; return engine.pluginCatalog() }
    readonly property var held: { tick; const l = engine.plugins(strip); return l && l[slot] ? l[slot] : ({ kind: "" }) }
    property int tick: 0
    function t(s) { return i18n.t(s, i18n.lang) }
    function kindOf(p) { if (p.builtIn) return "CHANNEL STAGES"; if (!p.fx) return "VST PLUG-INS"; const k = String(p.kind).replace("fx:", ""); for (const g in groups) if (groups[g].indexOf(k) >= 0) return g; return "OTHER" }
    readonly property var kinds: { const n = {}; for (let i = 0; i < all.length; ++i) { const k = kindOf(all[i]); n[k] = (n[k] || 0) + 1 }
        const l = [{ id: "ALL", count: all.length }]; if (n["CHANNEL STAGES"]) l.push({ id: "CHANNEL STAGES", count: n["CHANNEL STAGES"] })
        for (const g of groupOrder) if (n[g]) l.push({ id: g, count: n[g] })
        l.push({ id: "VST PLUG-INS", count: n["VST PLUG-INS"] || 0 }); return l }
    readonly property var shown: { const f = filter, r = []; for (let i = 0; i < all.length; ++i) { const p = all[i]
            if (f !== "") { if ((String(p.name) + " " + String(i18n.t(p.name ?? "", i18n.lang)) + " " + String(p.vendor || "") + " " + String(p.kind)).toLowerCase().indexOf(f) < 0) continue }
            else if (kindNow !== "ALL" && kindOf(p) !== kindNow) continue
            r.push(p) }
        return r }
    function choose(p) { engine.setPlugin(strip, slot, p.kind); tick++; picked(p.kind, p.name, !!p.builtIn); close() }
    modal: true; focus: true; padding: 12
    parent: Overlay.overlay
    width: Math.min(820, (parent ? parent.width : 900) - 40); height: Math.min(540, (parent ? parent.height : 600) - 40)
    x: parent ? Math.round((parent.width - width) / 2) : 0; y: parent ? Math.round((parent.height - height) / 2) : 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    onOpened: { tick++; find.text = ""; filter = ""; find.forceActiveFocus() }
    background: Rectangle { radius: 10; color: Theme.cardSolid; border.color: "#a78bfa" }
    component Key: Rectangle { property string label; property color hue: Theme.amber; property bool lit: false; signal hit(); implicitWidth: kl.implicitWidth + 18; implicitHeight: 24; radius: 6; opacity: enabled ? 1 : 0.4
        color: lit ? hue : kh.hovered ? Theme.ov(0.14) : Theme.cardRaised; border.color: lit ? Qt.lighter(hue, 1.3) : Theme.line
        HoverHandler { id: kh }
        Text { id: kl; anchors.centerIn: parent; text: i18n.t(parent.label, i18n.lang); color: parent.lit ? "#000" : Theme.ink; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
        MouseArea { anchors.fill: parent; onClicked: parent.hit() } }
    contentItem: ColumnLayout { spacing: 8
        RowLayout { spacing: 10
            Text { text: pc.t("PLUG-IN RACK"); color: "#a78bfa"; font.family: Theme.mono; font.pixelSize: 11; font.bold: true; font.letterSpacing: 2 }
            Text { text: "CH " + (pc.strip + 1 < 10 ? "0" : "") + (pc.strip + 1) + "  ·  " + pc.t("SLOT ") + (pc.slot + 1) + (pc.held.kind ? "  ·  " + pc.t("now: ") + i18n.t(pc.held.name ?? "", i18n.lang) : "  ·  " + pc.t("empty")); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9 }
            Item { Layout.fillWidth: true }
            TextField { id: find; objectName: "chooserFind"; Layout.preferredWidth: 220; implicitHeight: 24; leftPadding: 8; rightPadding: 8; topPadding: 0; bottomPadding: 0; placeholderText: pc.t("find by name or maker…"); placeholderTextColor: Theme.dim; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; selectByMouse: true
                background: Rectangle { radius: 6; color: Theme.cardRaised; border.color: find.activeFocus ? Theme.amber : Theme.line }
                onTextChanged: pc.filter = text.trim().toLowerCase()
                Keys.onReturnPressed: if (pc.shown.length === 1) pc.choose(pc.shown[0]) }   // one match left: Enter takes it
            Key { label: "✕"; implicitWidth: 26; onHit: pc.close() } }
        RowLayout { Layout.fillWidth: true; Layout.fillHeight: true; spacing: 10
            // THE KINDS
            ListView { id: kindList; objectName: "chooserKinds"; Layout.preferredWidth: 176; Layout.fillHeight: true; clip: true; spacing: 3; model: pc.kinds; boundsBehavior: Flickable.StopAtBounds
                delegate: Rectangle { width: kindList.width; height: 26; radius: 6; readonly property bool on: pc.filter === "" && pc.kindNow === modelData.id
                    color: on ? "#a78bfa" : kdH.hovered ? Theme.ov(0.12) : Theme.ov(0.05); border.color: Theme.lineSoft; opacity: pc.filter === "" ? 1 : 0.5
                    HoverHandler { id: kdH }
                    Text { anchors.left: parent.left; anchors.leftMargin: 8; anchors.verticalCenter: parent.verticalCenter; text: i18n.t(modelData.id, i18n.lang); color: parent.on ? "#000" : Theme.ink; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                    Text { anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; text: modelData.count; color: parent.on ? "#000" : Theme.dim; font.family: Theme.mono; font.pixelSize: 8 }
                    MouseArea { anchors.fill: parent; onClicked: { find.text = ""; pc.kindNow = modelData.id } } } }
            // THE CHOICES
            Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: 8; color: Theme.chrome; border.color: Theme.line; clip: true
                GridView { id: grid; objectName: "chooserGrid"; anchors.fill: parent; anchors.margins: 8; clip: true; model: pc.shown; boundsBehavior: Flickable.StopAtBounds
                    readonly property int cols: Math.max(1, Math.floor(width / 196)); cellWidth: Math.floor((width - 8) / cols); cellHeight: 38
                    ScrollBar.vertical: ScrollBar { policy: grid.contentHeight > grid.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff; width: 6 }
                    delegate: Item { width: grid.cellWidth; height: grid.cellHeight
                        Rectangle { anchors.fill: parent; anchors.margins: 2; radius: 6; readonly property bool here: pc.held.kind !== "" && pc.held.kind === modelData.kind
                            color: here ? Qt.rgba(0.65, 0.55, 0.98, 0.30) : cdH.hovered ? Theme.ov(0.14) : Theme.ov(0.05); border.color: here ? "#a78bfa" : cdH.hovered ? Theme.amber : Theme.lineSoft
                            HoverHandler { id: cdH }
                            Text { anchors.left: parent.left; anchors.right: tag.left; anchors.leftMargin: 8; anchors.rightMargin: 4; y: 4; elide: Text.ElideRight; text: i18n.t(modelData.name ?? "", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
                            Text { anchors.left: parent.left; anchors.right: parent.right; anchors.leftMargin: 8; anchors.rightMargin: 8; y: 19; elide: Text.ElideRight; text: modelData.builtIn ? pc.t("channel stage") : modelData.fx ? i18n.t(pc.kindOf(modelData), i18n.lang) : (modelData.vendor || pc.t("plug-in")); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
                            Rectangle { id: tag; anchors.right: parent.right; anchors.rightMargin: 6; y: 5; width: tg.implicitWidth + 8; height: 12; radius: 3; color: modelData.builtIn ? Theme.ov(0.12) : modelData.fx ? Qt.rgba(0.65, 0.55, 0.98, 0.35) : Qt.rgba(0.22, 0.74, 0.97, 0.30)
                                Text { id: tg; anchors.centerIn: parent; text: modelData.builtIn ? "CH" : modelData.fx ? "FX" : (modelData.format || "VST3"); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 6; font.bold: true } }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: pc.choose(modelData) } } } }
                Text { visible: grid.count === 0; anchors.centerIn: parent; width: parent.width - 40; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 9
                    text: pc.filter !== "" ? pc.t("nothing by that name") : pc.kindNow === "VST PLUG-INS" ? (engine.vstScanning ? pc.t("Looking for VST plug-ins …") : pc.t("No VST3 / VST2 plug-ins found: add folders on PLUGINS, then RESCAN")) : pc.t("nothing here") } } }
        RowLayout { spacing: 6
            Key { objectName: "rackProQ"; label: "ADD PRO-Q"; onHit: { pc.proQ(); pc.close() } }
            Key { label: (engine.vstScanning ? "SCANNING…" : "RESCAN VST") + "  (" + engine.vstCount + ")"; enabled: !engine.vstScanning; onHit: settings.rescanVst() }
            Text { Layout.fillWidth: true; elide: Text.ElideRight; text: pc.shown.length + " " + pc.t("shown") + "  ·  " + pc.t("FabFilter and Pro-Q are trademarks of FabFilter; not affiliated"); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
            Key { visible: pc.held.kind !== ""; label: pc.held.bypass ? "SWITCH ON" : "BYPASS"; hue: Theme.emerald; onHit: { engine.setPluginBypass(pc.strip, pc.slot, !pc.held.bypass); pc.tick++ } }
            Key { visible: pc.held.kind !== ""; label: "CLEAR SLOT"; hue: "#ff4d6d"; onHit: { engine.setPlugin(pc.strip, pc.slot, ""); pc.close() } }
            Key { label: "CLOSE"; onHit: pc.close() } }
    }
}
