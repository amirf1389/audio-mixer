// FX SENDS (1.28): two effect return buses, FX REVERB (the HALL REVERB) and FX DELAY (the SYNC DELAY), with a send knob per strip, and
// VOICE PRESETS on a strip: ROBOT (ring modulator and metallic comb), HIGH (+5 semitones) and DEEP (-5 semitones, the PITCH SHIFTER).
import QtQuick
import AmixOS
import QtQuick.Controls
import QtQuick.Layouts

Flickable {
    id: page
    objectName: "fxSendsPage"
    readonly property var f: { studio.tick; engine.stripTick; return studio.fxSends() }
    function db(x) { return x <= -60 ? "OFF" : (x > 0 ? "+" : "") + x.toFixed(1) + " dB" }
    contentHeight: col.implicitHeight + 24; clip: true
    ColumnLayout {
        id: col; width: parent.width - 20; x: 10; y: 10; spacing: 10
        Panel {
            Layout.fillWidth: true; title: i18n.t("CREATIVE FX SENDS", i18n.lang)
            subtitle: i18n.t("ON puts the HALL REVERB on FX bus 1 and the SYNC DELAY on FX bus 2, both returning into the master. Each strip sends to them after its fader; the effect itself is edited on EFFECTS.", i18n.lang)
            RowLayout { spacing: 6
                SKey { label: page.f.on ? "FX SENDS ON" : "FX SENDS OFF"; on: page.f.on ?? false; onColor: Theme.emerald; onClicked: studio.setFxSendsOn(!page.f.on) }
                Item { Layout.fillWidth: true }
                Text { text: i18n.t("REVERB: FX bus ", i18n.lang) + ((page.f.reverbBus ?? 8) - 7) + i18n.t(" · DELAY: FX bus ", i18n.lang) + ((page.f.delayBus ?? 9) - 7); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 } }
            Repeater {
                model: Math.min((page.f.strips ?? []).length, 12)
                delegate: RowLayout { Layout.fillWidth: true; spacing: 8
                    readonly property var s: page.f.strips[index]
                    Text { text: (index + 1) + " " + i18n.t(s.name ?? "", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; Layout.preferredWidth: 110; elide: Text.ElideRight }
                    Text { text: i18n.t("REVERB", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8 }
                    MSlider { Layout.fillWidth: true; from: -60; to: 10; value: s.reverbDb; tint: Theme.cyan; enabled: page.f.on; onMoved: studio.setFxSend(index, "reverb", value) }
                    Text { text: page.db(s.reverbDb); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; Layout.preferredWidth: 56 }
                    Text { text: i18n.t("DELAY", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8 }
                    MSlider { Layout.fillWidth: true; from: -60; to: 10; value: s.delayDb; tint: Theme.amber; enabled: page.f.on; onMoved: studio.setFxSend(index, "delay", value) }
                    Text { text: page.db(s.delayDb); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; Layout.preferredWidth: 56 }
                    Repeater { model: ["off", "robot", "high", "deep"]; delegate: SKey { implicitWidth: 52; label: modelData.toUpperCase(); on: s.preset === modelData; onColor: modelData === "off" ? Theme.muted : Theme.danger; onClicked: studio.setVoicePreset(index, modelData) } } }
            }
        }
    }
}
