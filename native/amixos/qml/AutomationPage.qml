// AUTOMATION (1.28): VOICE-CONTROLLED & GAME-AWARE AUTO-DUCKING (the console's DUCKER with a voice-activity key and a game-level condition)
// and CONTEXT-AWARE SCENE SWITCHING (rules on the foreground program, a GAME capture, the microphone's silence and the clock).
import QtQuick
import AmixOS
import QtQuick.Controls
import QtQuick.Layouts

Flickable {
    id: page
    objectName: "automationPage"
    readonly property var dk: engine.duckState
    readonly property var lv: studio.live
    readonly property var rl: { studio.tick; return studio.rules() }
    readonly property var conds: ["APP IN FRONT", "GAME CAPTURE", "MIC SILENT", "TIME"]
    function inList(l, i) { return (l ?? []).indexOf(i) >= 0 }
    function toggle(l, i) { const c = (l ?? []).slice(); const k = c.indexOf(i); if (k >= 0) c.splice(k, 1); else c.push(i); return c }
    function hhmm(m) { return String(Math.floor(m / 60)).padStart(2, "0") + ":" + String(m % 60).padStart(2, "0") }
    contentHeight: col.implicitHeight + 24; clip: true
    ColumnLayout {
        id: col; width: parent.width - 20; x: 10; y: 10; spacing: 10
        Panel {
            Layout.fillWidth: true; title: i18n.t("VOICE-CONTROLLED & GAME-AWARE DUCKING", i18n.lang)
            subtitle: i18n.t("VOICE: the key strips open the ducker only when a voice is detected (energy over the noise floor and a speech-like, not noise-like, spectrum), so a fan or a keyboard does not duck. GAME-AWARE: the targets are lowered only while they are loud and you speak; when you stop they come back after HOLD and RELEASE.", i18n.lang)
            RowLayout { spacing: 6
                SKey { label: page.dk.on ? "DUCKING ON" : "DUCKING OFF"; on: page.dk.on ?? false; onColor: Theme.emerald; onClicked: engine.setDuck({ on: !page.dk.on }) }
                SKey { label: "VOICE KEY (VAD)"; on: page.dk.vad ?? false; onColor: Theme.cyan; onClicked: engine.setDuck({ vad: !page.dk.vad }) }
                SKey { label: "GAME-AWARE"; on: page.dk.gameAware ?? false; onColor: Theme.amber; onClicked: engine.setDuck({ gameAware: !page.dk.gameAware }) }
                Item { Layout.fillWidth: true }
                Rectangle { implicitWidth: 96; implicitHeight: 24; radius: 5; color: page.lv.duckVoice ? Theme.emerald : Theme.ov(0.06); Text { anchors.centerIn: parent; text: i18n.t("VOICE", i18n.lang); color: page.lv.duckVoice ? "#000" : Theme.dim; font.family: Theme.mono; font.pixelSize: 9; font.bold: true } }
                Rectangle { implicitWidth: 96; implicitHeight: 24; radius: 5; color: page.lv.duckGameLoud ? Theme.amber : Theme.ov(0.06); Text { anchors.centerIn: parent; text: i18n.t("GAME LOUD", i18n.lang); color: page.lv.duckGameLoud ? "#000" : Theme.dim; font.family: Theme.mono; font.pixelSize: 9; font.bold: true } }
                Text { text: (page.lv.duckGrDb ?? 0).toFixed(1) + " dB"; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 11; font.bold: true; Layout.preferredWidth: 70; horizontalAlignment: Text.AlignRight } }
            ColumnLayout { Layout.fillWidth: true; spacing: 6
                ColumnLayout { Layout.fillWidth: true
                    Text { text: i18n.t("KEY: the voice (microphones)", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9 }
                    Flow { Layout.fillWidth: true; spacing: 4; Repeater { model: Math.min(engine.strips, 16); delegate: SKey { implicitWidth: 92; label: (index + 1) + " " + (engine.stripState[index] ? engine.stripState[index].name ?? "" : ""); on: page.inList(page.dk.keyStrips, index); onColor: Theme.cyan; onClicked: engine.setDuck({ keyStrips: page.toggle(page.dk.keyStrips, index) }) } } } }
                ColumnLayout { Layout.fillWidth: true
                    Text { text: i18n.t("TARGETS: lowered (game, music)", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9 }
                    Flow { Layout.fillWidth: true; spacing: 4; Repeater { model: Math.min(engine.strips, 16); delegate: SKey { implicitWidth: 92; label: (index + 1) + " " + (engine.stripState[index] ? engine.stripState[index].name ?? "" : ""); on: page.inList(page.dk.targetStrips, index); onColor: Theme.amber; onClicked: engine.setDuck({ targetStrips: page.toggle(page.dk.targetStrips, index) }) } } } } }
            GridLayout { Layout.fillWidth: true; columns: page.width > 1000 ? 2 : 1; columnSpacing: 16
                SRow { Layout.fillWidth: true; label: "DEPTH"; from: -40; to: 0; value: page.dk.depth ?? -12; valueText: (page.dk.depth ?? -12).toFixed(0) + " dB"; onMoved: (x) => engine.setDuck({ depth: x }) }
                SRow { Layout.fillWidth: true; label: "GAME LEVEL"; from: -60; to: 0; value: page.dk.gameDb ?? -30; valueText: (page.dk.gameDb ?? -30).toFixed(0) + " dBFS"; onMoved: (x) => engine.setDuck({ gameDb: x }) }
                SRow { Layout.fillWidth: true; label: "ATTACK"; from: 1; to: 500; value: page.dk.attack ?? 20; valueText: Math.round(page.dk.attack ?? 20) + " ms"; onMoved: (x) => engine.setDuck({ attack: x }) }
                SRow { Layout.fillWidth: true; label: "HOLD"; from: 0; to: 3000; value: page.dk.hold ?? 300; valueText: Math.round(page.dk.hold ?? 300) + " ms"; onMoved: (x) => engine.setDuck({ hold: x }) }
                SRow { Layout.fillWidth: true; label: "RELEASE"; from: 10; to: 3000; value: page.dk.release ?? 600; valueText: Math.round(page.dk.release ?? 600) + " ms"; onMoved: (x) => engine.setDuck({ release: x }) }
                SRow { Layout.fillWidth: true; label: "VOICE SENSITIVITY"; value: page.dk.vadSens ?? 0.5; valueText: Math.round((page.dk.vadSens ?? 0.5) * 100) + " %"; onMoved: (x) => engine.setDuck({ vadSens: x }) } }
        }
        Panel {
            Layout.fillWidth: true; title: i18n.t("CONTEXT-AWARE SCENE SWITCHING", i18n.lang)
            subtitle: i18n.t("Rules recall a scene (SCENES page) when the program in front changes, a capture of a GAME program plays, the microphone stays silent, or at a time of day. A rule must hold for DEBOUNCE seconds, fires once each time it becomes true, the highest priority wins, and no two switches come within 5 s. Read on this computer only.", i18n.lang)
            RowLayout { spacing: 6
                SKey { label: page.rl.on ? "RULES ON" : "RULES OFF"; on: page.rl.on ?? false; onColor: Theme.emerald; onClicked: studio.setRulesOn(!page.rl.on) }
                SKey { label: "+ APP"; onClicked: studio.addRule("app") }
                SKey { label: "+ GAME"; onClicked: studio.addRule("game") }
                SKey { label: "+ MIC SILENT"; onClicked: studio.addRule("silent") }
                SKey { label: "+ TIME"; onClicked: studio.addRule("time") }
                Item { Layout.fillWidth: true }
                Text { text: page.rl.last ? i18n.t(page.rl.last, i18n.lang) : i18n.t("in front now: ", i18n.lang) + (page.lv.foreground || "-"); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 } }
            SRow { Layout.fillWidth: true; label: "DEBOUNCE"; from: 0; to: 10; value: page.rl.debounce ?? 2; valueText: (page.rl.debounce ?? 2).toFixed(1) + " s"; onMoved: (x) => studio.setRuleTiming(x, 5) }
            RowLayout { Layout.fillWidth: true; spacing: 6
                Text { text: i18n.t("GAME PROGRAMS (names, comma separated)", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9 }
                Field { Layout.fillWidth: true; text: page.rl.gameNames ?? ""; font.family: Theme.mono; font.pixelSize: 9; color: Theme.ink; background: Rectangle { color: Theme.deep; radius: 4; border.color: Theme.line } onEditingFinished: studio.setGameNames(text) } }
            Repeater {
                model: page.rl.list ?? []
                delegate: RowLayout { Layout.fillWidth: true; spacing: 6
                    SKey { label: modelData.on ? "ON" : "OFF"; on: modelData.on; onColor: Theme.emerald; implicitWidth: 44; onClicked: studio.setRule(index, { on: !modelData.on }) }
                    Text { text: i18n.t(page.conds[modelData.cond], i18n.lang); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; Layout.preferredWidth: 100 }
                    Field { visible: modelData.cond === 0; Layout.preferredWidth: 180; text: modelData.app; placeholderText: i18n.t("program name", i18n.lang); font.family: Theme.mono; font.pixelSize: 9; color: Theme.ink; background: Rectangle { color: Theme.deep; radius: 4; border.color: Theme.line } onEditingFinished: studio.setRule(index, { app: text }) }
                    Text { visible: modelData.cond === 1; text: i18n.t("a GAME program's capture is playing", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9; Layout.preferredWidth: 180 }
                    SRow { visible: modelData.cond === 2; Layout.preferredWidth: 260; label: "FOR"; from: 5; to: 300; value: modelData.seconds; valueText: Math.round(modelData.seconds) + " s"; onMoved: (x) => studio.setRule(index, { seconds: x }) }
                    Text { visible: modelData.cond === 3; text: page.hhmm(modelData.from) + " - " + page.hhmm(modelData.to); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; Layout.preferredWidth: 90 }
                    SKey { visible: modelData.cond === 3; label: "FROM +1 H"; onClicked: studio.setRule(index, { from: (modelData.from + 60) % 1440 }) }
                    SKey { visible: modelData.cond === 3; label: "TO +1 H"; onClicked: studio.setRule(index, { to: (modelData.to + 60) % 1440 }) }
                    Item { Layout.fillWidth: true }
                    Text { text: i18n.t("RECALL SCENE", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8 }
                    SKey { label: "-"; implicitWidth: 26; onClicked: studio.setRule(index, { scene: Math.max(0, modelData.scene - 1) }) }
                    Text { text: (modelData.scene + 1) + " " + i18n.t((engine.scenes[modelData.scene] && !engine.scenes[modelData.scene].empty) ? engine.scenes[modelData.scene].name : "empty", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; Layout.preferredWidth: 110; elide: Text.ElideRight }
                    SKey { label: "+"; implicitWidth: 26; onClicked: studio.setRule(index, { scene: Math.min(15, modelData.scene + 1) }) }
                    SKey { label: "PRIORITY " + modelData.priority; onClicked: studio.setRule(index, { priority: (modelData.priority + 1) % 10 }) }
                    SKey { label: "REMOVE"; onColor: Theme.danger; onClicked: studio.removeRule(index) } }
            }
        }
    }
}
