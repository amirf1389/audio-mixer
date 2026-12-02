// VOICE AI (1.28): per strip, AI DENOISE (noise profile LEARN + spectral gate), DE-REVERB (late-reverb suppression), AUTO-GAIN (LUFS
// target, SLOW / FAST) and the 2-STAGE COMPRESSOR (leveler + fast compressor, AUTO thresholds). Each is an FX+ insert in the strip's own
// plug-in rack, so it also shows (and can be reordered or bypassed) on the MIXER. Measured signal processing, not a trained model.
import QtQuick
import AmixOS
import QtQuick.Controls
import QtQuick.Layouts

Flickable {
    id: page
    objectName: "voiceAiPage"
    property int strip: 0
    readonly property var v: { studio.tick; engine.stripTick; return studio.voice(page.strip) }
    readonly property var dn: v.denoise ?? ({})
    readonly property var ag: v.autogain ?? ({})
    readonly property var ts: v.twostage ?? ({})
    function val(t, id, d) { return t.values && t.values[id] !== undefined ? t.values[id] : d }
    function txt(t, id) { return t.texts && t.texts[id] !== undefined ? t.texts[id] : "" }
    contentHeight: col.implicitHeight + 24; clip: true
    ColumnLayout {
        id: col; width: parent.width - 20; x: 10; y: 10; spacing: 10
        Panel {
            Layout.fillWidth: true; title: i18n.t("VOICE AI", i18n.lang)
            subtitle: i18n.t("Pick a microphone strip. Each tool is an insert in that strip's plug-in rack (MIXER shows it too). Signal processing measured on test signals: it cannot separate two voices or a voice from loud music.", i18n.lang)
            StripPick { Layout.fillWidth: true; strip: page.strip; onPicked: (s) => page.strip = s }
        }
        GridLayout {
            Layout.fillWidth: true; columns: page.width > 1100 ? 3 : 1; columnSpacing: 10; rowSpacing: 10
            Panel {
                Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; title: i18n.t("AI DENOISE + DE-REVERB", i18n.lang)
                subtitle: i18n.t("LEARN: switch it on during a pause so it hears only the noise, then off; the noise profile is kept. Without it the noise floor is tracked by itself. DE-REVERB takes off the room's late tail using the room's RT60 (the ROOM & MIC CALIBRATION measures it). 10.7 ms latency.", i18n.lang)
                RowLayout { spacing: 6
                    SKey { label: page.dn.on ? "ON" : "OFF"; on: page.dn.on ?? false; onColor: Theme.emerald; onClicked: studio.setVoiceTool(page.strip, "denoise", !(page.dn.on ?? false)) }
                    SKey { label: "LEARN NOISE"; enabledKey: page.dn.on ?? false; on: page.val(page.dn, "learn", 0) >= 0.5; onColor: Theme.amber; onClicked: studio.learnNoise(page.strip, page.val(page.dn, "learn", 0) < 0.5) }
                    Text { text: page.txt(page.dn, "learn"); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 9 } }
                SRow { Layout.fillWidth: true; label: "REDUCE"; value: page.val(page.dn, "reduce", 0.6); valueText: page.txt(page.dn, "reduce"); tint: Theme.emerald; enabled: page.dn.on ?? false; onMoved: (x) => studio.setVoiceParam(page.strip, "denoise", "reduce", x) }
                SRow { Layout.fillWidth: true; label: "SENSITIVITY"; value: page.val(page.dn, "sense", 0.5); valueText: page.txt(page.dn, "sense"); tint: Theme.emerald; enabled: page.dn.on ?? false; onMoved: (x) => studio.setVoiceParam(page.strip, "denoise", "sense", x) }
                SRow { Layout.fillWidth: true; label: "DE-REVERB"; value: page.val(page.dn, "dereverb", 0); valueText: page.txt(page.dn, "dereverb"); tint: Theme.cyan; enabled: page.dn.on ?? false; onMoved: (x) => studio.setVoiceParam(page.strip, "denoise", "dereverb", x) }
                SRow { Layout.fillWidth: true; label: "ROOM RT60"; value: page.val(page.dn, "rt60", 0.14); valueText: page.txt(page.dn, "rt60"); tint: Theme.cyan; enabled: page.dn.on ?? false; onMoved: (x) => studio.setVoiceParam(page.strip, "denoise", "rt60", x) }
            }
            Panel {
                Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; title: i18n.t("AUTO-GAIN", i18n.lang)
                subtitle: i18n.t("Steers the strip's short-term loudness (LUFS, 3 s) to the TARGET: SLOW 1 dB/s up, 3 dB/s down; FAST 6 and 12 dB/s. It holds under the GATE, so the room is not pulled up between sentences.", i18n.lang)
                RowLayout { spacing: 6
                    SKey { label: page.ag.on ? "ON" : "OFF"; on: page.ag.on ?? false; onColor: Theme.emerald; onClicked: studio.setVoiceTool(page.strip, "autogain", !(page.ag.on ?? false)) }
                    SKey { label: "SLOW"; enabledKey: page.ag.on ?? false; on: page.val(page.ag, "speed", 0) < 0.5; onClicked: studio.setVoiceParam(page.strip, "autogain", "speed", 0) }
                    SKey { label: "FAST"; enabledKey: page.ag.on ?? false; on: page.val(page.ag, "speed", 0) >= 0.5; onClicked: studio.setVoiceParam(page.strip, "autogain", "speed", 1) } }
                SRow { Layout.fillWidth: true; label: "TARGET"; value: page.val(page.ag, "target", 0.6); valueText: page.txt(page.ag, "target"); enabled: page.ag.on ?? false; onMoved: (x) => studio.setVoiceParam(page.strip, "autogain", "target", x) }
                SRow { Layout.fillWidth: true; label: "RANGE"; value: page.val(page.ag, "range", 0.625); valueText: page.txt(page.ag, "range"); enabled: page.ag.on ?? false; onMoved: (x) => studio.setVoiceParam(page.strip, "autogain", "range", x) }
                SRow { Layout.fillWidth: true; label: "GATE"; value: page.val(page.ag, "gate", 0.5); valueText: page.txt(page.ag, "gate"); enabled: page.ag.on ?? false; onMoved: (x) => studio.setVoiceParam(page.strip, "autogain", "gate", x) }
            }
            Panel {
                Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; title: i18n.t("2-STAGE COMPRESSION", i18n.lang)
                subtitle: i18n.t("Stage 1 is a slow leveler (RMS to TARGET within RANGE); stage 2 is the console's fast compressor. AUTO sets the leveler's gate 10 dB over the measured noise floor and stage 2's threshold from the measured level and crest.", i18n.lang)
                RowLayout { spacing: 6
                    SKey { label: page.ts.on ? "ON" : "OFF"; on: page.ts.on ?? false; onColor: Theme.emerald; onClicked: studio.setVoiceTool(page.strip, "twostage", !(page.ts.on ?? false)) }
                    SKey { label: "AUTO"; enabledKey: page.ts.on ?? false; on: page.val(page.ts, "mode", 1) >= 0.5; onClicked: studio.setVoiceParam(page.strip, "twostage", "mode", 1) }
                    SKey { label: "MANUAL"; enabledKey: page.ts.on ?? false; on: page.val(page.ts, "mode", 1) < 0.5; onClicked: studio.setVoiceParam(page.strip, "twostage", "mode", 0) } }
                SRow { Layout.fillWidth: true; label: "TARGET"; value: page.val(page.ts, "target", 0.6154); valueText: page.txt(page.ts, "target"); enabled: page.ts.on ?? false; onMoved: (x) => studio.setVoiceParam(page.strip, "twostage", "target", x) }
                SRow { Layout.fillWidth: true; label: "RANGE"; value: page.val(page.ts, "range", 0.5); valueText: page.txt(page.ts, "range"); enabled: page.ts.on ?? false; onMoved: (x) => studio.setVoiceParam(page.strip, "twostage", "range", x) }
                SRow { Layout.fillWidth: true; label: "THRESHOLD"; value: page.val(page.ts, "thresh", 0.65); valueText: page.txt(page.ts, "thresh"); enabled: (page.ts.on ?? false) && page.val(page.ts, "mode", 1) < 0.5; onMoved: (x) => studio.setVoiceParam(page.strip, "twostage", "thresh", x) }
                SRow { Layout.fillWidth: true; label: "RATIO"; value: page.val(page.ts, "ratio", 0.1579); valueText: page.txt(page.ts, "ratio"); enabled: page.ts.on ?? false; onMoved: (x) => studio.setVoiceParam(page.strip, "twostage", "ratio", x) }
                SRow { Layout.fillWidth: true; label: "OUTPUT"; value: page.val(page.ts, "out", 0.5); valueText: page.txt(page.ts, "out"); enabled: page.ts.on ?? false; onMoved: (x) => studio.setVoiceParam(page.strip, "twostage", "out", x) }
            }
        }
    }
}
