// CINEMA 128: an object pan stage beside the stereo mix. 128 inputs (a 7.1.2 BED of 10 fixed channels + 118 OBJECTS), each listening to
// one strip; an object is placed anywhere around, above and below the listener. Heard from SPEAKERS (2.0 .. 9.1.6) and / or HEADPHONES.
// The stage has its own MASTER (room reverb, compressor, limiter, level, LFE) and shows the first six rack slots of the input's strip,
// so its plug-ins open from here. Our own renderer: not a Dolby Atmos renderer, and it writes no Dolby Atmos files.
import QtQuick
import AmixOS   // this module: brings the Theme singleton (a plain directory import would see Theme as an ordinary type)
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    objectName: "cinemaPage"
    property int sel: 10          // the input shown on the right (0-9 the bed, 10-127 the objects)
    property int rev: 0
    property var mt: ({ inputs: [], speakers: [], ears: [0, 0], gr: 0 })
    readonly property var cur: { rev; return cinema.input(sel) }
    readonly property var lays: cinema.layouts()
    readonly property var lay: lays[cinema.layout] || lays[0]
    readonly property var slots: { rev; return cur.strip >= 0 ? engine.plugins(cur.strip).slice(0, 6) : [] }
    readonly property var choices: { const l = [{ kind: "", name: page.t("ADD A PLUG-IN…") }]; const fx = engine.fxCatalog(); for (let i = 0; i < fx.length; ++i) l.push({ kind: "fx:" + fx[i].kind, name: fx[i].name })
        const v = engine.vstCatalog(); for (let i = 0; i < v.length; ++i) l.push({ kind: v[i].kind, name: v[i].name + "  (" + v[i].format + ")" }); return l }
    readonly property var stripNames: { rev; const l = [page.t("— free —")]; for (let i = 0; i < engine.strips; ++i) { const s = engine.stripLite(i); l.push((i + 1) + "  " + ((s && s.name) || "CH " + (i + 1))) } return l }
    function t(s) { return i18n.t(s, i18n.lang) }
    function db(v) { return v > 0.00001 ? Math.max(0, Math.min(1, (20 * Math.log(v) / Math.LN10 + 60) / 60)) : 0 }
    function put(az, el, dist, spread, room) { cinema.place(sel, az, el, dist, spread, room) }
    function stripLabel(st) { if (st < 0) return ""; const s = engine.stripLite(st); return (st + 1) + " " + ((s && s.name) || "CH " + (st + 1)) }
    function openSlot(k) { const p = slots[k]; if (!p || !p.kind) return; if (!(p.vst && !p.pending && engine.openPluginWindow(cur.strip, k))) plugEd.openFor(cur.strip, k, p.kind, p.name) }
    Connections { target: cinema; function onMoved() { page.rev++; dial.requestPaint() } function onChanged() { page.rev++; dial.requestPaint() } }
    Connections { target: engine; function onStripsChanged() { page.rev++ } ignoreUnknownSignals: true }
    Timer { interval: 90; repeat: true; running: page.visible && cinema.on; onTriggered: page.mt = cinema.meters() }
    PluginEditor { id: plugEd; parent: Overlay.overlay }
    component Btn: Rectangle { property string label; property bool on: false; property color onColor: Theme.amber; signal clicked(); implicitWidth: Math.max(48, bl.implicitWidth + 16); implicitHeight: 22; radius: 8
        color: on ? onColor : Theme.cardRaised; border.color: on ? Qt.lighter(onColor, 1.3) : Theme.line; opacity: enabled ? 1 : 0.4
        Text { id: bl; anchors.centerIn: parent; text: i18n.t(parent.label, i18n.lang); color: parent.on ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; onClicked: parent.clicked() } }
    component Knob: RowLayout { property string label; property real from; property real to; property real value; property string unit; property int digits: 0; signal moved(real v); spacing: 8; Layout.fillWidth: true
        Text { text: i18n.t(label, i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8; Layout.preferredWidth: 74 }
        MSlider { Layout.fillWidth: true; from: parent.from; to: parent.to; value: parent.value; onMoved: parent.moved(value) }
        Text { text: parent.value.toFixed(parent.digits) + " " + unit; color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; Layout.preferredWidth: 54 } }
    component Head: Text { color: Theme.amber; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; font.letterSpacing: 2 }
    Flickable { id: pageScroll; objectName: "pageScroll"; anchors.fill: parent; contentWidth: width; contentHeight: Math.max(height, 620); clip: true
        boundsBehavior: Flickable.StopAtBounds; interactive: contentHeight > height + 1; ScrollIndicator.vertical: ScrollIndicator { }
    ColumnLayout { x: 10; y: 10; width: pageScroll.width - 20; height: pageScroll.contentHeight - 20; spacing: 8
        Rectangle { Layout.fillWidth: true; implicitHeight: 38; radius: 8; color: Theme.card; border.color: cinema.on ? Theme.emerald : Theme.line
            RowLayout { anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10; spacing: 8
                Head { text: "CINEMA 128" }
                Btn { objectName: "cinemaOn"; label: cinema.on ? "STAGE: ON" : "STAGE: OFF"; on: cinema.on; onColor: Theme.emerald; onClicked: cinema.on = !cinema.on }
                Text { text: page.t("ROOM"); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8 }
                Combo { objectName: "cinemaLayout"; Layout.preferredWidth: 110; model: page.lays.map(function (l) { return l.name }); currentIndex: cinema.layout; onActivated: function (i) { cinema.layout = i } }
                Btn { objectName: "cinemaSpk"; label: "SPEAKERS"; on: cinema.speakers; onColor: "#f472b6"; onClicked: cinema.speakers = !cinema.speakers }
                Text { visible: cinema.speakers; text: page.t("FIRST OUTPUT"); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8 }
                Combo { visible: cinema.speakers; Layout.preferredWidth: 58; model: 31; currentIndex: cinema.firstOutput; displayText: String(cinema.firstOutput + 1); delegate: ItemDelegate { width: 58; height: 22; contentItem: Text { text: index + 1; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9 } } onActivated: function (i) { cinema.firstOutput = i } }
                Btn { objectName: "cinemaEars"; label: "HEADPHONES"; on: cinema.headphones; onColor: Theme.cyan; onClicked: cinema.headphones = !cinema.headphones }
                Item { Layout.fillWidth: true }
                Text { text: cinema.active + " / 128 " + page.t("in use"); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
                Btn { label: "CLEAR ALL"; onClicked: cinema.clearAll() } } }
        Text { visible: cinema.note !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: cinema.note; color: Theme.amber; font.family: Theme.mono; font.pixelSize: 9 }
        RowLayout { Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
            // THE 128 INPUTS
            Rectangle { Layout.fillHeight: true; Layout.preferredWidth: 214; radius: Theme.radius; color: Theme.card; border.color: Theme.line; clip: true
                ColumnLayout { anchors.fill: parent; anchors.margins: 8; spacing: 4
                    Head { text: page.t("INPUTS") + "  ·  10 " + page.t("BED") + " + 118 " + page.t("OBJECTS") }
                    ListView { id: inList; objectName: "cinemaInputs"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: 128; boundsBehavior: Flickable.StopAtBounds; ScrollIndicator.vertical: ScrollIndicator { }
                        delegate: Rectangle { width: inList.width; height: 20; radius: 3; readonly property var d: { page.rev; return cinema.input(index) }
                            color: page.sel === index ? Theme.orange : d.strip >= 0 ? Theme.ov(0.10) : "transparent"
                            Rectangle { anchors.left: parent.left; anchors.bottom: parent.bottom; height: 2; width: parent.width * page.db(page.mt.inputs[index] || 0); color: Theme.emerald }
                            Text { x: 4; width: 62; anchors.verticalCenter: parent.verticalCenter; text: d.name; color: page.sel === index ? "#000" : d.bed ? "#f472b6" : Theme.cyan; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                            Text { x: 70; width: parent.width - 74; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight; text: d.strip >= 0 ? page.stripLabel(d.strip) : "·"; color: page.sel === index ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8 }
                            MouseArea { anchors.fill: parent; onClicked: page.sel = index } } } } }
            // THE ROOM FROM ABOVE: the speakers of the layout, every input in use, drag the selected object
            Rectangle { Layout.fillHeight: true; Layout.fillWidth: true; Layout.minimumWidth: 240; radius: Theme.radius; color: Theme.chrome; border.color: Theme.line; clip: true
                Canvas { id: dial; objectName: "cinemaDial"; anchors.fill: parent; anchors.margins: 10
                    readonly property real rad: Math.max(20, Math.min(width, height) / 2 - 16)
                    property int tick: page.rev; onTickChanged: requestPaint()
                    Connections { target: Theme; function onDarkChanged() { dial.requestPaint() } }
                    function rOf(dist) { return Math.min(1, Math.log(1 + dist) / Math.log(11)) * rad }
                    onPaint: { const g = getContext("2d"), cx = width / 2, cy = height / 2; g.clearRect(0, 0, width, height); g.strokeStyle = Theme.ov(0.14); g.lineWidth = 1
                        for (let k = 1; k <= 4; k++) { g.beginPath(); g.arc(cx, cy, rad * k / 4, 0, 2 * Math.PI); g.stroke() }
                        g.beginPath(); g.moveTo(cx - rad, cy); g.lineTo(cx + rad, cy); g.moveTo(cx, cy - rad); g.lineTo(cx, cy + rad); g.stroke()
                        g.fillStyle = Theme.dim; g.font = "9px monospace"; g.fillText(page.t("FRONT"), cx - 14, cy - rad - 4); g.fillText(page.t("BEHIND"), cx - 16, cy + rad + 12)
                        g.fillStyle = Theme.ov(0.5); g.beginPath(); g.arc(cx, cy, 7, 0, 2 * Math.PI); g.fill(); g.beginPath(); g.moveTo(cx - 4, cy - 6); g.lineTo(cx, cy - 12); g.lineTo(cx + 4, cy - 6); g.fill()
                        if (cinema.speakers) { const sp = page.lay.speakers; for (let k = 0; k < sp.length; k++) { const s = sp[k]; if (s.lfe) continue; const a = s.az * Math.PI / 180, r = rad * (s.el > 0 ? 0.62 : 0.98), x = cx + Math.sin(a) * r, y = cy - Math.cos(a) * r   // the height speakers are drawn inside the ring
                            const lv = page.db(page.mt.speakers[k] || 0); g.fillStyle = s.el > 0 ? "#f9a8d4" : "#f472b6"; g.globalAlpha = 0.45 + 0.55 * lv; g.fillRect(x - 13, y - 6, 26, 12); g.globalAlpha = 1; g.fillStyle = "#000"; g.font = "bold 7px monospace"; g.fillText(s.name, x - s.name.length * 2.1, y + 3) } }
                        const u = cinema.used(); for (let i = 0; i < u.length; ++i) { const o = u[i]; if (o.lfe) continue; const a = o.az * Math.PI / 180, r = o.bed ? rad * (o.el > 0 ? 0.50 : 0.86) : rOf(o.dist), x = cx + Math.sin(a) * r, y = cy - Math.cos(a) * r, me = o.input === page.sel
                            g.fillStyle = me ? Theme.orange : o.bed ? "#be185d" : o.el > 15 ? "#7dd3fc" : o.el < -15 ? "#1d4ed8" : Theme.cyan; g.beginPath(); if (o.bed) g.rect(x - 5, y - 5, 10, 10); else g.arc(x, y, me ? 9 : 6, 0, 2 * Math.PI); g.fill()
                            g.fillStyle = o.bed ? "#fff" : "#000"; g.font = "bold 7px monospace"; const n = o.bed ? "" : String(o.input - 9); g.fillText(n, x - n.length * 2.1, y + 3) } }
                    MouseArea { anchors.fill: parent
                        function place(mx, my) { const c = page.cur; if (c.bed || c.strip < 0) return; const dx = mx - width / 2, dy = height / 2 - my, r = Math.min(1, Math.hypot(dx, dy) / dial.rad); page.put(Math.round(Math.atan2(dx, dy) * 180 / Math.PI), c.el, Math.max(0.3, Math.pow(11, r) - 1), c.spread, c.room) }
                        onPressed: function (m) { place(m.x, m.y) } onPositionChanged: function (m) { if (pressed) place(m.x, m.y) } } }
                Text { anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 8; width: parent.width - 16; wrapMode: Text.WordWrap; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7
                    text: page.t("The room from above. Squares: the bed. Dots: objects (light = above, dark = below). Drag the orange dot; ELEVATION lifts it over or under the listener.") } }
            // THE SELECTED INPUT, ITS SIX PLUG-IN SLOTS, THE STAGE'S MASTER
            ColumnLayout { Layout.fillHeight: true; Layout.preferredWidth: 400; Layout.maximumWidth: 400; spacing: 8
                Rectangle { Layout.fillWidth: true; implicitHeight: inCol.implicitHeight + 20; radius: Theme.radius; color: Theme.card; border.color: Theme.line
                    ColumnLayout { id: inCol; x: 10; y: 10; width: parent.width - 20; spacing: 6
                        RowLayout { spacing: 8
                            Text { text: page.cur.name; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 12; font.bold: true; Layout.preferredWidth: 76 }
                            Combo { objectName: "cinemaStrip"; Layout.fillWidth: true; model: page.stripNames; currentIndex: page.cur.strip + 1; onActivated: function (i) { cinema.assign(page.sel, i - 1) } }
                            Btn { objectName: "cinemaAdd"; label: "+ MIXER STRIP " + (engine.selectedStrip + 1); onClicked: { const k = cinema.addObject(engine.selectedStrip); if (k >= 0) { page.sel = k; inList.positionViewAtIndex(k, ListView.Contain) } } } }
                        RowLayout { spacing: 4; visible: !page.cur.bed
                            Repeater { model: [["FRONT", 0, 0], ["RIGHT", 90, 0], ["BEHIND", 180, 0], ["LEFT", -90, 0], ["ABOVE", 0, 90], ["BELOW", 0, -90]]; delegate: Btn { label: modelData[0]; onClicked: page.put(modelData[1], modelData[2], page.cur.dist, page.cur.spread, page.cur.room) } } }
                        Knob { visible: !page.cur.bed; label: "AZIMUTH"; from: -180; to: 180; value: page.cur.az; unit: "°"; onMoved: function (v) { page.put(v, page.cur.el, page.cur.dist, page.cur.spread, page.cur.room) } }
                        Knob { visible: !page.cur.bed; label: "ELEVATION"; from: -90; to: 90; value: page.cur.el; unit: "°"; onMoved: function (v) { page.put(page.cur.az, v, page.cur.dist, page.cur.spread, page.cur.room) } }
                        Knob { visible: !page.cur.bed; label: "DISTANCE"; from: 0.3; to: 10; digits: 1; value: page.cur.dist; unit: "m"; onMoved: function (v) { page.put(page.cur.az, page.cur.el, v, page.cur.spread, page.cur.room) } }
                        Knob { visible: !page.cur.bed; label: "SPREAD"; from: 0; to: 100; value: page.cur.spread * 100; unit: "%"; onMoved: function (v) { page.put(page.cur.az, page.cur.el, page.cur.dist, v / 100, page.cur.room) } }
                        Knob { visible: !page.cur.lfe; label: "ROOM SEND"; from: 0; to: 100; value: page.cur.room * 100; unit: "%"; onMoved: function (v) { page.put(page.cur.az, page.cur.el, page.cur.dist, page.cur.spread, v / 100) } }
                        Text { visible: page.cur.bed; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8; text: page.t("A bed channel has a fixed place in the room. Pick the strip that carries it; its fader sets its level.") } } }
                Rectangle { objectName: "cinemaRack"; Layout.fillWidth: true; implicitHeight: rkCol.implicitHeight + 20; radius: Theme.radius; color: Theme.card; border.color: Theme.line
                    ColumnLayout { id: rkCol; x: 10; y: 10; width: parent.width - 20; spacing: 4
                        RowLayout { Head { text: page.t("PLUG-INS") + "  ·  6 " + page.t("SLOTS") } Text { text: page.cur.strip >= 0 ? page.stripLabel(page.cur.strip) : page.t("pick a strip first"); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8 } Item { Layout.fillWidth: true }
                            Btn { label: "OPEN ALL"; enabled: page.cur.strip >= 0; onClicked: { for (let k = 0; k < page.slots.length; ++k) { const p = page.slots[k]; if (p.kind && p.vst && !p.pending) engine.openPluginWindow(page.cur.strip, k) } } } }
                        Repeater { model: 6; delegate: RowLayout { spacing: 4; Layout.fillWidth: true; readonly property var p: page.slots[index] || ({ kind: "", name: "" })
                                Text { text: index + 1; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; Layout.preferredWidth: 10 }
                                Text { visible: p.kind !== ""; Layout.fillWidth: true; elide: Text.ElideRight; text: p.name || p.kind; color: p.bypass ? Theme.dim : Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
                                Combo { visible: p.kind === ""; enabled: page.cur.strip >= 0; Layout.fillWidth: true; implicitHeight: 20; model: page.choices; textRole: "name"; currentIndex: 0
                                    onActivated: function (i) { if (i > 0) { engine.setPlugin(page.cur.strip, index, page.choices[i].kind); page.rev++ } currentIndex = 0 } }
                                Btn { visible: p.kind !== ""; label: "OPEN"; onColor: Theme.cyan; onClicked: page.openSlot(index) }
                                Btn { visible: p.kind !== ""; label: p.bypass ? "OFF" : "ON"; on: !p.bypass; onColor: Theme.emerald; onClicked: { engine.setPluginBypass(page.cur.strip, index, !p.bypass); page.rev++ } }
                                Btn { visible: p.kind !== ""; label: "✕"; implicitWidth: 24; onClicked: { engine.setPlugin(page.cur.strip, index, ""); page.rev++ } } } } } }
                Rectangle { objectName: "cinemaMaster"; Layout.fillWidth: true; Layout.fillHeight: true; implicitHeight: msCol.implicitHeight + 20; radius: Theme.radius; color: Theme.card; border.color: Theme.line
                    ColumnLayout { id: msCol; x: 10; y: 10; width: parent.width - 20; spacing: 6
                        RowLayout { Head { text: page.t("STAGE MASTER") } Item { Layout.fillWidth: true }
                            Text { text: page.t("GAIN REDUCTION ") + (page.mt.gr || 0).toFixed(1) + " dB"; color: (page.mt.gr || 0) < -0.1 ? Theme.amber : Theme.dim; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                            Btn { objectName: "cinemaLimit"; label: cinema.limiter ? "LIMITER: ON" : "LIMITER: OFF"; on: cinema.limiter; onColor: Theme.emerald; onClicked: cinema.limiter = !cinema.limiter } }
                        Knob { label: "REVERB"; from: 0; to: 100; value: cinema.room * 100; unit: "%"; onMoved: function (v) { cinema.room = v / 100 } }
                        Knob { label: "DECAY"; from: 0.3; to: 12; digits: 1; value: 0.3 + cinema.decay * cinema.decay * 11.7; unit: "s"; onMoved: function (v) { cinema.decay = Math.sqrt(Math.max(0, (v - 0.3) / 11.7)) } }
                        Knob { label: "COMPRESSOR"; from: 0; to: 100; value: cinema.compressor * 100; unit: "%"; onMoved: function (v) { cinema.compressor = v / 100 } }
                        Knob { label: "MASTER"; from: -40; to: 12; digits: 1; value: cinema.masterDb; unit: "dB"; onMoved: function (v) { cinema.masterDb = v } }
                        Knob { label: "LFE"; from: -40; to: 12; digits: 1; value: cinema.lfeDb; unit: "dB"; onMoved: function (v) { cinema.lfeDb = v } }
                        Row { spacing: 3; Layout.fillWidth: true; height: 44
                            Repeater { model: cinema.speakers ? page.lay.speakers : [{ name: "L" }, { name: "R" }]
                                delegate: Column { spacing: 2; width: 20
                                    Rectangle { width: 8; height: 30; anchors.horizontalCenter: parent.horizontalCenter; color: Theme.ov(0.08); radius: 2
                                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; radius: 2; height: parent.height * page.db(cinema.speakers ? (page.mt.speakers[index] || 0) : (page.mt.ears[index] || 0)); color: height > parent.height * 0.97 ? Theme.amber : Theme.emerald } }
                                    Text { width: 20; horizontalAlignment: Text.AlignHCenter; text: modelData.name; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 6 } } } }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7
                            text: page.t("A strip on the stage leaves the stereo mix; its fader, mute, solo and plug-ins still work. HEADPHONES joins the main mix before the master. This is our own object renderer, not a Dolby Atmos renderer.") } } } } }
    } }
}
