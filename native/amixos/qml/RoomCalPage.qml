// ROOM & MIC CALIBRATION (1.28): one click from the setup. QUIET (the noise floor) -> TEST SOUND (pink noise or a sweep on the outputs)
// -> DECAY (the room's RT60) -> VOICE (speak 3 s) -> the suggestions (input gain to -12 dBFS peaks, HPF, denoise, de-reverb, gate) -> APPLY
// sets them on the microphone strip in one click (trim, crossover, gate, AI DENOISE insert). Measured with am::cal; nothing leaves the computer.
import QtQuick
import AmixOS
import QtQuick.Controls
import QtQuick.Layouts

Flickable {
    id: page
    objectName: "roomCalPage"
    property int strip: 0
    property bool sweep: false
    readonly property var c: { studio.tick; return studio.cal() }
    readonly property var r: c.result ?? ({})
    readonly property var steps: ["QUIET", "TEST SOUND", "DECAY", "VOICE", "RESULT"]
    readonly property int stepNow: c.state === "room" ? Math.min(2, Math.floor((c.progress ?? 0) * 4.5)) : c.state === "roomdone" || c.state === "voice" ? 3 : c.state === "done" || c.state === "applied" ? 4 : -1
    function dbs(x) { return x <= -119 ? "-" : x.toFixed(1) + " dB" }
    contentHeight: col.implicitHeight + 24; clip: true
    ColumnLayout {
        id: col; width: parent.width - 20; x: 10; y: 10; spacing: 10
        Panel {
            Layout.fillWidth: true; title: i18n.t("ROOM & MIC CALIBRATION", i18n.lang)
            subtitle: i18n.t("Pick the microphone strip, turn the speakers to a normal listening level and press START. The console plays 2 s of test sound and listens to the room, then asks you to speak for 3 s. APPLY sets the suggested input gain, high-pass, noise reduction, de-reverb and gate on the strip.", i18n.lang)
            StripPick { Layout.fillWidth: true; count: Math.min(engine.strips, 12); strip: page.strip; onPicked: (s) => page.strip = s }
            RowLayout { spacing: 6
                SKey { label: "PINK NOISE"; on: !page.sweep; onColor: Theme.cyan; onClicked: page.sweep = false }
                SKey { label: "SWEEP"; on: page.sweep; onColor: Theme.cyan; onClicked: page.sweep = true }
                SKey { objectName: "calStart"; label: "START"; on: true; onColor: Theme.emerald; onClicked: studio.calStart(page.strip, page.sweep) }
                SKey { label: "SPEAK NOW (3 s)"; enabledKey: page.c.state === "roomdone"; on: page.c.state === "roomdone"; onColor: Theme.amber; onClicked: studio.calVoice() }
                SKey { label: "APPLY"; enabledKey: page.c.state === "done"; on: page.c.state === "done"; onColor: Theme.emerald; onClicked: studio.calApply() }
                SKey { label: "CANCEL"; onClicked: studio.calCancel() }
                Item { Layout.fillWidth: true }
                Text { text: i18n.t(page.c.note ?? "", i18n.lang); color: page.c.state === "failed" ? Theme.danger : Theme.muted; font.family: Theme.mono; font.pixelSize: 9 } }
            RowLayout { Layout.fillWidth: true; spacing: 4
                Repeater { model: page.steps; delegate: Rectangle { Layout.fillWidth: true; implicitHeight: 26; radius: 5
                    color: index < page.stepNow ? Qt.rgba(0.204, 0.827, 0.6, 0.30) : index === page.stepNow ? Theme.amber : Theme.ov(0.06)
                    Text { anchors.centerIn: parent; text: (index + 1) + " " + i18n.t(modelData, i18n.lang); color: index === page.stepNow ? "#000" : Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true } } } }
        }
        GridLayout {
            Layout.fillWidth: true; columns: page.width > 1000 ? 2 : 1; columnSpacing: 10; rowSpacing: 10
            Panel {
                Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; title: i18n.t("MEASURED", i18n.lang)
                GridLayout { columns: 2; columnSpacing: 20; rowSpacing: 4
                    Repeater { model: [["NOISE FLOOR", page.dbs(page.r.noiseFloorDb ?? -120) + "FS RMS"], ["LOW RUMBLE SHARE", Math.round((page.r.rumble ?? 0) * 100) + " %"], ["TEST SOUND AT THE MIC", page.dbs(page.r.roomLevelDb ?? -120) + "FS"], ["PEAK", page.dbs(page.r.peakDb ?? -120) + "FS"],
                                       ["ROOM RT60", (page.r.rt60 ?? 0) > 0 ? (page.r.rt60).toFixed(2) + " s" : "-"], ["VOICE PEAK", page.dbs(page.r.voicePeakDb ?? -120) + "FS"], ["VOICE RMS", page.dbs(page.r.voiceRmsDb ?? -120) + "FS"], ["VOICE OVER NOISE", (page.r.snrDb ?? 0).toFixed(1) + " dB"]]
                        delegate: RowLayout { Text { text: i18n.t(modelData[0], i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9; Layout.preferredWidth: 170 } Text { text: modelData[1]; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 11; font.bold: true } } } }
            }
            Panel {
                Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; title: i18n.t("SUGGESTED FOR THE STRIP", i18n.lang)
                GridLayout { columns: 2; columnSpacing: 20; rowSpacing: 4
                    Repeater { model: [["INPUT GAIN", ((page.r.gainDb ?? 0) > 0 ? "+" : "") + (page.r.gainDb ?? 0).toFixed(1) + " dB"], ["HIGH-PASS", Math.round(page.r.hpfHz ?? 80) + " Hz, 12 dB/oct"], ["NOISE REDUCTION", "-" + Math.round((page.r.denoise ?? 0) * 30) + " dB"],
                                       ["DE-REVERB", (page.r.dereverb ?? 0) > 0 ? Math.round(page.r.dereverb * 100) + " %" : "OFF"], ["GATE", (page.r.gateDb ?? -50).toFixed(0) + " dBFS"]]
                        delegate: RowLayout { Text { text: i18n.t(modelData[0], i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9; Layout.preferredWidth: 170 } Text { text: modelData[1]; color: Theme.emerald; font.family: Theme.mono; font.pixelSize: 11; font.bold: true } } } }
                Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: i18n.t("Input gain brings your voice's peaks to -12 dBFS; the high-pass follows the rumble share; noise reduction follows the voice-over-noise ratio; de-reverb follows the RT60; the gate sits 10 dB over the noise floor after the gain.", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 }
            }
        }
    }
}
