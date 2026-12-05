// PRO TOOLS (PRO, STUDIO, MASTER, ULTIMATE): MULTITRACK RECORDER (the chosen channels and the master bus, one WAV or FLAC file per track, into a
// timestamped session folder), ADVANCED ANALYZER (goniometer / phase scope, correlation, loudness history) and SESSION NOTES with a
// marker list. BASIC sees each card locked with UPGRADE. The analyzer draws only while the page is shown, a few times a second, from the
// engine's existing scope and loudness taps (no extra audio work).
import QtQuick
import AmixOS
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    objectName: "proToolsPage"
    readonly property bool pro: proTools.allowed(engine.edition) || proTools.preview
    readonly property bool ult: proTools.isUltimate(engine.edition) || proTools.preview
    readonly property int trackLimit: proTools.preview ? 100 : proTools.tracksFor(engine.edition)
    // the recorder's channels: every licensed channel (CHANNEL EXTEND packs and ULTIMATE add banks of 32), shown a bank at a time
    property int bank: 0
    readonly property int banks: Math.max(1, Math.ceil(engine.licensedChannels / 32))
    property int autoMarkMin: 0   // ULTIMATE: a marker every N minutes while recording (0 = off)
    property bool autoReport: true
    property var lastTracks: []
    property int replayTick: 0
    function micList() { const l = []; for (const p of micStrips.text.split(/[ ,;]+/)) { const n = parseInt(p); if (n >= 1 && n <= engine.licensedChannels) l.push(n - 1) } return l.length ? l : [0] }
    function highlight() { const f = engine.saveHighlight(0); hlNote.text = f !== "" ? i18n.t("Saved: ", i18n.lang) + f : i18n.t("Nothing held yet: switch the replay on first.", i18n.lang) }
    Shortcut { sequence: "F10"; enabled: page.visible && page.pro; onActivated: page.highlight() }
    function armedList() { const l = []; for (let i = 0; i < engine.licensedChannels; ++i) if (engine.armed(i)) l.push(i); return l }
    function arm(i, on) { if (on && engine.armedCount() >= page.trackLimit) { engine.recordMessage; armNote.text = i18n.t("This edition records up to ", i18n.lang) + page.trackLimit + i18n.t(" tracks at once", i18n.lang) + (page.ult ? "." : i18n.t(" (ULTIMATE: 100).", i18n.lang)); return } armNote.text = ""; engine.setArmed(i, on) }
    Timer { interval: Math.max(1, page.autoMarkMin) * 60000; repeat: true; running: page.ult && page.autoMarkMin > 0 && engine.recording
        onTriggered: proTools.addMarker(engine.recordSeconds, i18n.t("Auto ", i18n.lang) + Math.round(engine.recordSeconds / 60) + " min") }
    property var pairs: []
    property real corr: 0
    property string sessionDir: ""
    component Card: Rectangle { property string title; property string objName; property bool ultOnly: false; readonly property bool open: ultOnly ? page.ult : page.pro; default property alias body: inner.data; objectName: objName
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 240; radius: 8; color: Theme.ov(0.04); border.color: Theme.lineSoft
        Text { id: ct; x: 12; y: 10; text: i18n.t(parent.title, i18n.lang); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 10; font.bold: true; font.letterSpacing: 2 }
        Item { id: inner; anchors.fill: parent; anchors.topMargin: 30; anchors.margins: 12; visible: parent.open }
        Rectangle { objectName: parent.objName + "Locked"; anchors.fill: parent; anchors.topMargin: 28; visible: !parent.open; color: Qt.rgba(0, 0, 0, 0.25); radius: 8
            Column { anchors.centerIn: parent; spacing: 8
                Text { anchors.horizontalCenter: parent.horizontalCenter; text: i18n.t("LOCKED", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 12; font.bold: true }
                Text { anchors.horizontalCenter: parent.horizontalCenter; text: i18n.t(parent.parent.parent.ultOnly ? "ULTIMATE has this tool." : "PRO, STUDIO, MASTER and ULTIMATE have this tool.", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 }
                Rectangle { objectName: "proUpgradeBtn"; anchors.horizontalCenter: parent.horizontalCenter; implicitWidth: ut.implicitWidth + 22; width: implicitWidth; height: 24; radius: 7; color: "transparent"; border.color: Theme.amber
                    Text { id: ut; anchors.centerIn: parent; text: i18n.t("UPGRADE", i18n.lang); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Window.window.current = "renew" } } } } }
    Timer { interval: 200; repeat: true; running: page.visible && page.pro && engine.uiAwake !== false
        onTriggered: { page.pairs = engine.lissajous(256); page.corr = proTools.correlationOf(page.pairs); const t = engine.telemetry; proTools.pushLoudness(t.momentary ?? -120, t.shortTerm ?? -120); gonio.requestPaint(); hist.requestPaint() } }
    ScrollView { anchors.fill: parent; anchors.margins: 12; contentWidth: availableWidth; clip: true
        GridLayout { width: parent.width; columns: width > 1100 ? 3 : 1; rowSpacing: 10; columnSpacing: 10
            // MULTITRACK RECORDER
            Card { title: "MULTITRACK RECORDER"; objName: "proRecorder"
                ColumnLayout { anchors.fill: parent; spacing: 6
                    Text { text: i18n.t("Tracks: pick the channels; each is its own file. Up to ", i18n.lang) + page.trackLimit + i18n.t(" tracks", i18n.lang) + (engine.licensedChannels > 32 ? i18n.t(", channels 1 to ", i18n.lang) + engine.licensedChannels : "") + "."; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    RowLayout { spacing: 4; visible: page.banks > 1; objectName: "proBanks"
                        Repeater { model: page.banks; delegate: Rectangle { objectName: "proBank" + index; width: 56; height: 18; radius: 5; color: page.bank === index ? Theme.amber : Theme.ov(0.08)
                            Text { anchors.centerIn: parent; text: (index * 32 + 1) + "-" + Math.min(engine.licensedChannels, index * 32 + 32); color: page.bank === index ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 7; font.bold: true }
                            MouseArea { anchors.fill: parent; onClicked: page.bank = index } } } }
                    RowLayout { spacing: 4
                        Button { objectName: "proArmBank"; text: i18n.t("ARM THESE", i18n.lang); enabled: !engine.recording; onClicked: { for (let i = page.bank * 32; i < Math.min(engine.licensedChannels, page.bank * 32 + 32); ++i) if (!engine.armed(i)) page.arm(i, true) } }
                        Button { objectName: "proArmNone"; text: i18n.t("ARM NONE", i18n.lang); enabled: !engine.recording; onClicked: { for (let i = 0; i < engine.licensedChannels; ++i) if (engine.armed(i)) engine.setArmed(i, false); armNote.text = "" } }
                        Text { text: { engine.recordMessage; return engine.armedCount() + " / " + page.trackLimit } color: Theme.amber; font.family: Theme.mono; font.pixelSize: 9; font.bold: true } }
                    Text { id: armNote; objectName: "proArmNote"; visible: text !== ""; color: Theme.danger; font.family: Theme.mono; font.pixelSize: 8; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    Flow { Layout.fillWidth: true; spacing: 3
                        Repeater { model: Math.max(0, Math.min(32, engine.licensedChannels - page.bank * 32)); delegate: Rectangle { readonly property int ch: page.bank * 32 + index; objectName: "proArm" + ch; width: 30; height: 20; radius: 5; readonly property bool on: { engine.recordMessage; engine.recordFolder; return engine.armed(ch) }
                            color: on ? Theme.danger : Theme.ov(0.08); Text { anchors.centerIn: parent; text: parent.ch + 1; color: parent.on ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
                            MouseArea { anchors.fill: parent; enabled: !engine.recording; onClicked: page.arm(parent.ch, !parent.on) } } } }
                    RowLayout { spacing: 6
                        Button { objectName: "proRecMaster"; text: engine.recordMaster ? i18n.t("MASTER BUS: ON", i18n.lang) : i18n.t("MASTER BUS: OFF", i18n.lang); enabled: !engine.recording; onClicked: engine.recordMaster = !engine.recordMaster }
                        Button { objectName: "proRecWav"; text: "WAV"; highlighted: engine.recordFormat !== 4; enabled: !engine.recording; onClicked: engine.recordFormat = 0 }
                        Button { objectName: "proRecFlac"; text: "FLAC"; highlighted: engine.recordFormat === 4; enabled: !engine.recording; onClicked: engine.recordFormat = 4 } }
                    RowLayout { spacing: 6
                        Button { objectName: "proRecStart"; text: engine.recording ? i18n.t("STOP", i18n.lang) : i18n.t("RECORD SESSION", i18n.lang)
                            onClicked: { if (engine.recording) { const secs = engine.recordSeconds; engine.stopRecording(); proTools.saveTo(page.sessionDir); if (page.ult && page.autoReport) proTools.saveReport(page.sessionDir, secs, page.lastTracks); return }
                                page.lastTracks = page.armedList(); if (page.ult) proTools.clearHistory();
                                const base = engine.recordFolder; const dir = proTools.makeSessionFolder(base); if (!dir) return; page.sessionDir = dir; engine.recordFolder = dir; engine.startRecording(); engine.recordFolder = base } }
                        Button { text: i18n.t("MARK", i18n.lang); enabled: engine.recording; onClicked: proTools.addMarker(engine.recordSeconds, "") }
                        Text { text: engine.recording ? engine.recordSeconds.toFixed(1) + " s" : ""; color: Theme.danger; font.family: Theme.mono; font.pixelSize: 10; font.bold: true } }
                    Text { objectName: "proRecSession"; text: page.sessionDir ? i18n.t("SESSION ", i18n.lang) + page.sessionDir : i18n.t("Each take goes into its own timestamped session folder.", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere }
                    Text { text: engine.recordMessage; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 7; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    Item { Layout.fillHeight: true } } }
            // ADVANCED ANALYZER
            Card { title: "ADVANCED ANALYZER"; objName: "proAnalyzer"
                ColumnLayout { anchors.fill: parent; spacing: 6
                    RowLayout { Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
                        Canvas { id: gonio; objectName: "proGonio"; Layout.preferredWidth: Math.min(parent.height, 200); Layout.preferredHeight: Layout.preferredWidth; renderStrategy: Canvas.Cooperative
                            onPaint: { const c = getContext("2d"); c.reset(); c.fillStyle = "#0a0b0d"; c.fillRect(0, 0, width, height); c.strokeStyle = "#2a2d33"; c.beginPath(); c.moveTo(width / 2, 0); c.lineTo(width / 2, height); c.moveTo(0, height / 2); c.lineTo(width, height / 2); c.stroke()
                                const g = proTools.goniometer(page.pairs); c.fillStyle = "#3ee6a8"; for (let i = 0; i + 1 < g.length; i += 2) c.fillRect(g[i] * width, g[i + 1] * height, 1.5, 1.5) } }
                        ColumnLayout { Layout.fillWidth: true; spacing: 4
                            Text { text: i18n.t("CORRELATION", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
                            Text { objectName: "proCorr"; text: (page.corr >= 0 ? "+" : "") + page.corr.toFixed(2); color: page.corr < 0 ? Theme.danger : page.corr < 0.3 ? Theme.amber : Theme.emerald; font.family: Theme.mono; font.pixelSize: 20; font.bold: true }
                            Rectangle { Layout.fillWidth: true; height: 8; radius: 4; color: Theme.ov(0.08); Rectangle { x: (page.corr + 1) / 2 * (parent.width - 6); width: 6; height: 8; radius: 3; color: Theme.ink } }
                            Text { text: i18n.t("-1 out of phase · 0 wide · +1 mono", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 } } }
                    Text { text: i18n.t("LOUDNESS HISTORY (momentary, short-term LUFS)", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
                    Canvas { id: hist; objectName: "proLoudHistory"; Layout.fillWidth: true; Layout.preferredHeight: 70; renderStrategy: Canvas.Cooperative
                        onPaint: { const c = getContext("2d"); c.reset(); c.fillStyle = "#0a0b0d"; c.fillRect(0, 0, width, height); const h = proTools.loudHistory; const n = h.length / 2; if (n < 2) return
                            const y = v => height - (Math.max(-60, Math.min(0, v)) + 60) / 60 * height; for (let k = 0; k < 2; ++k) { c.strokeStyle = k ? "#f5b642" : "#4fb3ff"; c.beginPath(); for (let i = 0; i < n; ++i) { const px = i / 599 * width; if (i) c.lineTo(px, y(h[i * 2 + k])); else c.moveTo(px, y(h[k])) } c.stroke() } } }
                    Item { Layout.fillHeight: true } } }
            // SESSION NOTES / MARKERS
            Card { title: "SESSION NOTES"; objName: "proNotes"
                ColumnLayout { anchors.fill: parent; spacing: 6
                    RowLayout { spacing: 6; Layout.fillWidth: true
                        Field { id: mk; objectName: "proMarkerLabel"; Layout.fillWidth: true; placeholderText: i18n.t("marker name", i18n.lang) }
                        Button { objectName: "proAddMarker"; text: i18n.t("ADD MARKER", i18n.lang); onClicked: { proTools.addMarker(engine.recording ? engine.recordSeconds : 0, mk.text); mk.text = "" } } }
                    ListView { objectName: "proMarkerList"; Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 60; clip: true; model: proTools.markers
                        delegate: RowLayout { width: ListView.view.width; spacing: 6
                            Text { text: Number(modelData.t).toFixed(1) + " s"; color: Theme.amber; font.family: Theme.mono; font.pixelSize: 8; Layout.preferredWidth: 56 }
                            Text { text: modelData.label; color: Theme.ink; font.family: Theme.sans; font.pixelSize: 11; Layout.fillWidth: true; elide: Text.ElideRight }
                            Text { text: "✕"; color: Theme.muted; font.pixelSize: 10; MouseArea { anchors.fill: parent; onClicked: proTools.removeMarker(modelData.id) } } } }
                    TextArea { objectName: "proNotesText"; Layout.fillWidth: true; Layout.preferredHeight: 70; placeholderText: i18n.t("Session notes", i18n.lang); text: proTools.notes; wrapMode: TextEdit.Wrap; onEditingFinished: proTools.notes = text }
                    Button { text: i18n.t("SAVE TO SESSION", i18n.lang); enabled: page.sessionDir !== ""; onClicked: proTools.saveTo(page.sessionDir) } } }
            // STREAMER: COUGH, AUTO-DUCK, HIGHLIGHT REPLAY, ISOLATED VOD (PRO and above)
            Card { title: "STREAMER"; objName: "proStreamer"
                ColumnLayout { anchors.fill: parent; spacing: 5
                    RowLayout { spacing: 4
                        Text { text: i18n.t("MIC STRIPS", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
                        TextField { id: micStrips; objectName: "proMicStrips"; text: "1"; implicitWidth: 70; font.pixelSize: 10; placeholderText: "1,2" } }
                    Rectangle { objectName: "proCough"; Layout.fillWidth: true; height: 34; radius: 8; color: coughMa.pressed ? Theme.danger : Theme.ov(0.08)
                        Text { anchors.centerIn: parent; text: coughMa.pressed ? i18n.t("MUTED · release to talk", i18n.lang) : i18n.t("HOLD = COUGH (mic muted)", i18n.lang); color: coughMa.pressed ? "#000" : Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
                        MouseArea { id: coughMa; anchors.fill: parent; onPressed: engine.cough(page.micList(), true); onReleased: engine.cough([], false); onCanceled: engine.cough([], false) } }
                    Button { objectName: "proDuckOn"; text: engine.duckState.on ? i18n.t("AUTO-DUCK: ON (music drops when you talk)", i18n.lang) : i18n.t("AUTO-DUCK: OFF", i18n.lang); Layout.fillWidth: true
                        onClicked: { const l = page.micList(); const t = []; for (let i = 0; i < Math.min(engine.licensedChannels, 32); ++i) if (l.indexOf(i) < 0) t.push(i)
                            engine.setDuck(engine.duckState.on ? { on: false } : { on: true, keyStrips: l, targetStrips: t }) } }
                    Text { text: i18n.t("HIGHLIGHT REPLAY", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
                    RowLayout { spacing: 3
                        Repeater { model: [0, 30, 60, 120, 300]; delegate: Button { objectName: "proReplay" + modelData; text: modelData === 0 ? i18n.t("OFF", i18n.lang) : modelData + " s"; highlighted: engine.replayLength() === modelData; onClicked: { engine.setReplay(modelData); page.replayTick++ } } } }
                    Button { objectName: "proSaveHighlight"; Layout.fillWidth: true; enabled: { page.replayTick; return engine.replayLength() > 0 }
                        text: i18n.t("SAVE HIGHLIGHT (F10)", i18n.lang); onClicked: page.highlight() }
                    Text { id: hlNote; objectName: "proHighlightNote"; color: Theme.amber; font.family: Theme.mono; font.pixelSize: 7; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere }
                    Button { objectName: "proVod"; Layout.fillWidth: true; enabled: !engine.recording; text: i18n.t("ISOLATED VOD: ARM MIC + EVERY SOURCE", i18n.lang)
                        onClicked: { for (let i = 0; i < Math.min(engine.licensedChannels, page.trackLimit); ++i) if (!engine.armed(i)) page.arm(i, true) } }
                    Text { text: i18n.t("Each armed channel records to its own WAV (the MULTITRACK RECORDER), so a VOD can be remixed without the music, and the highlight buffer keeps the last minutes of the master in memory until you save them.", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    Item { Layout.fillHeight: true } } }
            // MOTORIZED FADERS (MACKIE CONTROL)
            Card { title: "MOTOR FADERS · MCU"; objName: "proMcu"
                ColumnLayout { anchors.fill: parent; spacing: 5
                    Text { text: i18n.t("A surface in Mackie Control mode (X-Touch, iCON, MCU...): pick its MIDI in and out. The motors follow scene recall and every fader move; a touched fader is never driven.", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    ComboBox { id: mcuIn; objectName: "proMcuIn"; Layout.fillWidth: true; model: net.midiInputs; textRole: "name"; displayText: currentIndex < 0 ? i18n.t("MIDI IN", i18n.lang) : currentText }
                    ComboBox { id: mcuOutBox; objectName: "proMcuOut"; Layout.fillWidth: true; model: net.midiOutputs; textRole: "name"; displayText: currentIndex < 0 ? i18n.t("MIDI OUT (motors, lights)", i18n.lang) : currentText }
                    RowLayout { spacing: 4
                        Button { objectName: "proMcuConnect"; text: net.mcuOn ? i18n.t("DISCONNECT", i18n.lang) : i18n.t("CONNECT", i18n.lang); enabled: net.mcuOn || mcuIn.currentIndex >= 0
                            onClicked: net.mcuOn ? net.openMcu("", "") : net.openMcu(net.midiInputs[mcuIn.currentIndex].id, mcuOutBox.currentIndex >= 0 ? net.midiOutputs[mcuOutBox.currentIndex].id : "") }
                        Button { text: i18n.t("RECALL", i18n.lang); enabled: net.mcuOn; onClicked: net.mcuRecall() }
                        Button { text: i18n.t("RESCAN", i18n.lang); onClicked: net.rescanMidi() } }
                    Text { text: net.mcuOn ? i18n.t("On · bank ", i18n.lang) + (net.mcuBank * 8 + 1) + "-" + (net.mcuBank * 8 + 8) : i18n.t("Off", i18n.lang); color: net.mcuOn ? Theme.emerald : Theme.dim; font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
                    Item { Layout.fillHeight: true } } }
            // ULTIMATE SESSION (ULTIMATE only)
            Card { title: "ULTIMATE SESSION"; objName: "proUltimate"; ultOnly: true
                ColumnLayout { anchors.fill: parent; spacing: 6
                    Text { text: i18n.t("ULTIMATE records up to 100 tracks in one take across all 300 channels, drops markers by itself and writes a session report next to the files.", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    Text { text: i18n.t("AUTO MARKER", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7 }
                    RowLayout { spacing: 4
                        Repeater { model: [0, 1, 5, 10, 30]; delegate: Button { objectName: "proAutoMark" + modelData; text: modelData === 0 ? i18n.t("OFF", i18n.lang) : modelData + i18n.t(" MIN", i18n.lang); highlighted: page.autoMarkMin === modelData; onClicked: page.autoMarkMin = modelData } } }
                    Button { objectName: "proAutoReport"; text: page.autoReport ? i18n.t("SESSION REPORT: ON", i18n.lang) : i18n.t("SESSION REPORT: OFF", i18n.lang); onClicked: page.autoReport = !page.autoReport }
                    Text { text: i18n.t("The report (report.txt): length, tracks, loudness peaks and average, markers and notes. Keep the analyzer card on screen while recording for the loudness.", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    Button { objectName: "proArmAllUlt"; text: i18n.t("ARM CHANNELS 1-100", i18n.lang); enabled: !engine.recording; onClicked: { for (let i = 0; i < Math.min(100, engine.licensedChannels); ++i) if (!engine.armed(i)) page.arm(i, true) } }
                    Button { text: i18n.t("SAVE REPORT NOW", i18n.lang); enabled: page.sessionDir !== ""; onClicked: proTools.saveReport(page.sessionDir, engine.recording ? engine.recordSeconds : 0, page.armedList()) }
                    Item { Layout.fillHeight: true } } }
        }
    }
}
