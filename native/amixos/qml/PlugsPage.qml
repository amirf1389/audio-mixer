// XLR · JACKS · APPS (1.27.3.17): one page for everything that plugs into the console.
//   XLR / LINE IN: every input socket of the open device with its live level; pick the channel it feeds, or XLR AUTO (the channel follows
//                  whichever socket carries a signal).
//   JACKS OUT:     every output socket (jack) of the open device: what it plays (MASTER, MONITOR, a bus or OFF), in L / R pairs.
//   APPS:          the programs playing now: put one on the next free stereo pair (named, with its preset), its ⏮ ⏯ ⏭, or give it back;
//                  AUTO CHANNELS on / off. Nothing inside a program is read: Windows' own per-program audio and media commands only.
import QtQuick
import AmixOS
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    objectName: "plugsPage"
    property int tab: 0
    property var ports: []
    property var progs: []
    property int sTick: 0
    Binding on sTick { when: page.visible; value: engine.stripTick; restoreMode: Binding.RestoreNone }
    function refresh() { page.ports = engine.inputPorts(); if (typeof apps !== "undefined") page.progs = apps.programs() }
    Timer { interval: 700; repeat: true; running: page.visible; triggeredOnStart: true; onTriggered: page.refresh() }
    readonly property var routes: engine.inputRoutes
    readonly property var outRoutes: engine.outputRoutes
    readonly property var srcMain: engine.outputSources.filter(s => s.group === "off" || s.group === "master" || s.group === "monitor" || s.group === "bus")
    function stripsOn(port) { const l = []; for (let s = 0; s < page.routes.length; ++s) if (page.routes[s] === port) l.push(s + 1); return l }
    function freePair() { const n = engine.strips; const used = s => { const r = page.routes[s]; return r !== undefined && r >= 0 && (r < engine.deviceInputs || r >= 272) }
        for (let s = Math.max(2, engine.deviceInputs + engine.deviceInputs % 2); s + 1 < n; s += 2) if (!used(s) && !used(s + 1)) return s; return -1 }

    component Key: Rectangle { property string text; property bool on: false; property color tint: Theme.amber; signal hit()
        implicitWidth: Math.max(44, kt.implicitWidth + 22); implicitHeight: 40; radius: 8; color: on ? tint : Theme.ov(0.07); border.color: on ? "transparent" : Theme.line
        Text { id: kt; anchors.centerIn: parent; text: parent.text; color: parent.on ? "#000" : Theme.ink; font.family: Theme.mono; font.pixelSize: 13; font.bold: true }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: parent.hit() } }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 14; spacing: 12
        RowLayout { spacing: 8
            Text { text: i18n.t("PLUG IN", i18n.lang); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 18; font.bold: true; font.letterSpacing: 3 }
            Repeater { model: ["XLR / LINE IN", "JACKS OUT", "APPS"]; delegate: Key { objectName: "plugsTab" + index; text: i18n.t(modelData, i18n.lang); on: page.tab === index; onHit: page.tab = index } }
            Item { Layout.fillWidth: true }
            Text { text: engine.running ? engine.deviceInputs + i18n.t(" inputs · ", i18n.lang) + engine.deviceOutputs + i18n.t(" outputs", i18n.lang) : i18n.t("No sound card open: pick one on CONNECTIONS", i18n.lang); color: engine.running ? Theme.muted : Theme.amber; font.family: Theme.mono; font.pixelSize: 12 }
            Key { text: i18n.t("CONNECTIONS", i18n.lang); onHit: root.current = "io" } }

        // ---- XLR / LINE IN
        ScrollView { visible: page.tab === 0; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; contentWidth: availableWidth
            ColumnLayout { width: parent.width; spacing: 8
                Text { visible: page.ports.length === 0; text: i18n.t("No input sockets: open a sound card or audio interface on CONNECTIONS.", i18n.lang); color: Theme.muted; font.pixelSize: 14 }
                Repeater { model: page.ports
                    delegate: Rectangle { Layout.fillWidth: true; implicitHeight: 64; radius: 10; color: Theme.card; border.color: modelData.live ? Theme.emerald : Theme.line
                        readonly property var chs: page.stripsOn(modelData.port)
                        RowLayout { anchors.fill: parent; anchors.margins: 12; spacing: 12
                            Rectangle { width: 14; height: 14; radius: 7; color: modelData.live ? Theme.emerald : Theme.ov(0.15) }
                            Text { text: modelData.label; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 18; font.bold: true; Layout.preferredWidth: 110 }
                            Rectangle { Layout.preferredWidth: 180; implicitHeight: 10; radius: 5; color: Theme.ov(0.08)
                                Rectangle { height: parent.height; radius: 5; width: parent.width * Math.max(0, Math.min(1, (modelData.db + 60) / 60)); color: modelData.db > -6 ? Theme.danger : modelData.db > -18 ? Theme.amber : Theme.emerald } }
                            Text { text: modelData.db <= -119 ? "−∞" : Number(modelData.db).toFixed(0) + " dB"; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 12; Layout.preferredWidth: 56 }
                            Text { text: chs.length ? i18n.t("→ CH ", i18n.lang) + chs.join(", ") : i18n.t("→ no channel", i18n.lang); color: chs.length ? Theme.cyan : Theme.dim; font.family: Theme.mono; font.pixelSize: 14; font.bold: true; Layout.fillWidth: true }
                            Key { text: "−"; onHit: { const s = (chs.length ? chs[0] - 1 : 1); engine.setInputRoute(Math.max(0, s - 1), modelData.port) } }
                            Key { text: "+"; onHit: { const s = (chs.length ? chs[0] - 1 : -1); engine.setInputRoute(Math.min(engine.strips - 1, s + 1), modelData.port) } }
                            Key { text: i18n.t("XLR AUTO", i18n.lang); tint: Theme.emerald; on: (page.sTick, chs.length > 0 && engine.xlrAuto(chs[0] - 1)); onHit: if (chs.length) engine.setXlrAuto(chs[0] - 1, !on) } } } }
                Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.dim; font.pixelSize: 12
                    text: i18n.t("Green = a signal is on that socket now. − / + moves the socket to the channel before / after. XLR AUTO: the channel takes whichever socket is live. Windows cannot tell whether a cable is plugged in, only whether sound arrives.", i18n.lang) } } }

        // ---- JACKS OUT
        ScrollView { visible: page.tab === 1; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; contentWidth: availableWidth
            ColumnLayout { width: parent.width; spacing: 8
                Text { visible: engine.deviceOutputs === 0; text: i18n.t("No output jacks: open a sound card on CONNECTIONS.", i18n.lang); color: Theme.muted; font.pixelSize: 14 }
                Repeater { model: engine.deviceOutputs
                    delegate: Rectangle { Layout.fillWidth: true; implicitHeight: 58; radius: 10; color: Theme.card; border.color: Theme.line
                        readonly property int out: index
                        readonly property int route: page.outRoutes[out] === undefined ? 0 : page.outRoutes[out]
                        RowLayout { anchors.fill: parent; anchors.margins: 10; spacing: 8
                            Text { text: i18n.t("JACK ", i18n.lang) + (out + 1) + (out % 2 ? " R" : " L"); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 16; font.bold: true; Layout.preferredWidth: 100 }
                            Flow { Layout.fillWidth: true; spacing: 6
                                Repeater { model: page.srcMain.filter(s => s.group !== "master" && s.group !== "monitor" ? s.group === "off" || s.name.endsWith(out % 2 ? " R" : " L") : (s.name.endsWith(out % 2 ? " R" : " L") || s.name.indexOf("MONO") >= 0))
                                    delegate: Key { text: modelData.name; on: route === modelData.index; tint: modelData.group === "master" ? Theme.orange : modelData.group === "monitor" ? Theme.emerald : modelData.group === "bus" ? Theme.cyan : Theme.danger
                                        onHit: engine.setOutputRoute(out, modelData.index) } } } } } } } }

        // ---- APPS
        ScrollView { visible: page.tab === 2; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; contentWidth: availableWidth
            ColumnLayout { width: parent.width; spacing: 8
                RowLayout { spacing: 8
                    Key { objectName: "plugsAutoChannels"; text: i18n.t("AUTO CHANNELS", i18n.lang); tint: Theme.emerald; on: typeof apps !== "undefined" && apps.autoAssign; onHit: apps.autoAssign = !apps.autoAssign }
                    Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; font.pixelSize: 12; text: typeof apps !== "undefined" ? apps.note : "" } }
                // MUSIC APP CHANNELS: the five services always shown as channels; each one says where it sits (or that it is not playing yet)
                Flow { Layout.fillWidth: true; spacing: 10
                    Repeater { model: [["SPOTIFY", "spotify", "#1DB954"], ["APPLE MUSIC", "applemusic|itunes", "#FA2D48"], ["YOUTUBE / YT MUSIC", "youtube|chrome|msedge|firefox|brave|opera", "#FF0033"], ["TIDAL", "tidal", "#00A3C4"], ["DEEZER", "deezer", "#A238FF"]]
                        delegate: Rectangle { objectName: "appChannel_" + modelData[1].split("|")[0]; width: 220; height: 132; radius: 12; color: Theme.card; border.color: prog ? modelData[2] : Theme.line; border.width: prog ? 2 : 1
                            readonly property var prog: page.progs.find(p => new RegExp(modelData[1], "i").test(p.name || "")) || null
                            readonly property var cap: prog && prog.slot >= 0 && typeof apps !== "undefined" ? apps.captures.find(c => c.slot === prog.slot) : null
                            Rectangle { anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; height: 6; radius: 3; color: modelData[2] }
                            Column { anchors.fill: parent; anchors.margins: 12; anchors.topMargin: 16; spacing: 6
                                Text { text: modelData[0]; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 15; font.bold: true }
                                Text { text: cap && cap.strips && cap.strips.length ? i18n.t("CH ", i18n.lang) + cap.strips.map(x => x + 1).join("-") : prog ? i18n.t("playing · not on a channel", i18n.lang) : i18n.t("not playing", i18n.lang)
                                    color: cap ? Theme.emerald : prog ? Theme.amber : Theme.dim; font.family: Theme.mono; font.pixelSize: 13; font.bold: true }
                                Row { spacing: 6
                                    Key { visible: !!prog && prog.slot < 0; text: i18n.t("PUT ON CHANNEL", i18n.lang); tint: Theme.cyan; onHit: { const s = page.freePair(); if (s >= 0) apps.capture(prog.id, prog.name, s, true); page.refresh() } }
                                    Repeater { model: cap ? [["⏮", "prev"], ["⏯", "play"], ["⏭", "next"]] : []
                                        delegate: Key { text: modelData[0]; onHit: apps.mediaKey(cap.slot, modelData[1]) } } } } } } }
                Text { visible: page.progs.length === 0; text: i18n.t("No program is playing sound now. Start Spotify, Apple Music, TIDAL, YouTube in a browser … and it appears here.", i18n.lang); color: Theme.muted; font.pixelSize: 14 }
                Repeater { model: page.progs
                    delegate: Rectangle { Layout.fillWidth: true; implicitHeight: 62; radius: 10; color: Theme.card; border.color: modelData.slot >= 0 ? Theme.emerald : Theme.line
                        readonly property var cap: typeof apps !== "undefined" && modelData.slot >= 0 ? apps.captures.find(c => c.slot === modelData.slot) : null
                        RowLayout { anchors.fill: parent; anchors.margins: 10; spacing: 8
                            Text { text: (modelData.name || "").replace(/\.exe$/i, "").toUpperCase(); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 16; font.bold: true; Layout.preferredWidth: 200; elide: Text.ElideRight }
                            Text { Layout.fillWidth: true; color: cap ? Theme.emerald : Theme.dim; font.family: Theme.mono; font.pixelSize: 13
                                text: cap && cap.strips && cap.strips.length ? i18n.t("on CH ", i18n.lang) + cap.strips.map(s => s + 1).join("-") : i18n.t("not on a channel", i18n.lang) }
                            Key { visible: modelData.slot < 0; text: i18n.t("PUT ON A CHANNEL", i18n.lang); tint: Theme.cyan
                                onHit: { const s = page.freePair(); if (s >= 0) apps.capture(modelData.id, modelData.name, s, true); page.refresh() } }
                            Repeater { model: modelData.slot >= 0 ? [["⏮", "prev"], ["⏯", "play"], ["⏭", "next"]] : []
                                delegate: Key { text: modelData[0]; onHit: apps.mediaKey(parent.parent.parent.slotNo, modelData[1]) } }
                            Key { visible: modelData.slot >= 0; text: i18n.t("RELEASE", i18n.lang); tint: Theme.danger; onHit: { apps.release(modelData.slot); page.refresh() } } }
                        readonly property int slotNo: modelData.slot } } } }
    }
}
