// STREAM MIX (1.28): the DUAL-STREAM buses (a STREAM mix for the audience and a MONITOR mix for you, a send from every strip to each),
// INSTANT GAME & VOICE CHAT ISOLATION (voice chat to MONITOR only), the COPYRIGHT MUTE (STREAM SAFE: the strips marked MEDIA leave the
// STREAM mix, you still hear them), the BROADCAST DELAY with BLEEP / DUMP, the MIX-MINUS MATRIX and the optional camera PRESENCE check.
import QtQuick
import AmixOS
import QtQuick.Controls
import QtQuick.Layouts

Flickable {
    id: page
    objectName: "streamMixPage"
    readonly property var d: { studio.tick; engine.stripTick; return studio.dual() }
    readonly property var a: { studio.tick; return studio.air() }
    readonly property var mm: { studio.tick; return studio.mixMinus() }
    readonly property var pr: { studio.tick; studio.live; return studio.presence() }
    function db(x) { return x <= -60 ? "OFF" : (x > 0 ? "+" : "") + x.toFixed(1) + " dB" }
    contentHeight: col.implicitHeight + 24; clip: true
    Shortcut { sequence: "B"; enabled: page.visible; onActivated: studio.bleep() }
    ColumnLayout {
        id: col; width: parent.width - 20; x: 10; y: 10; spacing: 10
        Panel {
            Layout.fillWidth: true; title: i18n.t("DUAL-STREAM BUSES", i18n.lang)
            subtitle: i18n.t("Two independent mixes on two AUX buses: STREAM (what your audience hears) and MONITOR (what you hear). Every strip sends to each at its own level, after its fader. STREAM leaves on its bus outputs (ROUTING), with the broadcast delay when it is on.", i18n.lang)
            RowLayout { spacing: 6
                SKey { objectName: "dualOn"; label: page.d.on ? "DUAL-STREAM ON" : "DUAL-STREAM OFF"; on: page.d.on ?? false; onColor: Theme.emerald; onClicked: studio.setDualOn(!page.d.on) }
                SKey { label: "VOICE CHAT ISOLATION"; on: page.d.isolateChat ?? false; onColor: Theme.cyan; onClicked: studio.setIsolateChat(!page.d.isolateChat) }
                SKey { label: "STREAM SAFE (COPYRIGHT MUTE)"; on: page.d.streamSafe ?? false; onColor: Theme.danger; onClicked: studio.setStreamSafe(!page.d.streamSafe) }
                Item { Layout.fillWidth: true }
                Text { text: i18n.t("STREAM: outputs ", i18n.lang) + ((page.d.streamOut ?? 14) + 1) + "-" + ((page.d.streamOut ?? 14) + 2) + i18n.t(" · MONITOR: outputs ", i18n.lang) + ((page.d.monitorOut ?? 16) + 1) + "-" + ((page.d.monitorOut ?? 16) + 2); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 } }
            Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: i18n.t("CHAT: a voice-chat program's strip (isolation keeps it off the STREAM). MEDIA: music you may not broadcast (STREAM SAFE takes it off the STREAM). Nothing is fingerprinted and no service is asked.", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9 }
            Repeater {
                model: Math.min((page.d.strips ?? []).length, 12)
                delegate: RowLayout { Layout.fillWidth: true; spacing: 8
                    readonly property var s: page.d.strips[index]
                    Text { text: (index + 1) + " " + i18n.t(s.name ?? "", i18n.lang); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; Layout.preferredWidth: 110; elide: Text.ElideRight }
                    Text { text: i18n.t("STREAM", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8 }
                    MSlider { Layout.fillWidth: true; from: -60; to: 10; value: s.streamDb; tint: Theme.emerald; enabled: page.d.on; onMoved: studio.setDualStrip(index, "streamDb", value) }
                    Text { text: (s.chat && page.d.isolateChat) || (s.media && page.d.streamSafe) ? i18n.t("OFF AIR", i18n.lang) : page.db(s.streamDb); color: (s.chat && page.d.isolateChat) || (s.media && page.d.streamSafe) ? Theme.danger : Theme.ink; font.family: Theme.mono; font.pixelSize: 8; Layout.preferredWidth: 60 }
                    Text { text: i18n.t("MONITOR", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8 }
                    MSlider { Layout.fillWidth: true; from: -60; to: 10; value: s.monitorDb; tint: Theme.cyan; enabled: page.d.on; onMoved: studio.setDualStrip(index, "monitorDb", value) }
                    Text { text: page.db(s.monitorDb); color: Theme.ink; font.family: Theme.mono; font.pixelSize: 8; Layout.preferredWidth: 60 }
                    SKey { label: "CHAT"; on: s.chat; onColor: Theme.cyan; implicitWidth: 52; onClicked: studio.setDualStrip(index, "chat", !s.chat) }
                    SKey { label: "MEDIA"; on: s.media; onColor: Theme.amber; implicitWidth: 56; onClicked: studio.setDualStrip(index, "media", !s.media) } }
            }
        }
        GridLayout {
            Layout.fillWidth: true; columns: page.width > 1100 ? 2 : 1; columnSpacing: 10; rowSpacing: 10
            Panel {
                Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; title: i18n.t("BROADCAST DELAY · PROFANITY SHIELD", i18n.lang)
                subtitle: i18n.t("The STREAM mix is held 1 to 5 seconds, so a BLEEP lands before it is on air. BLEEP (key B on this page, Ctrl+Shift+B anywhere) covers BLEEP BACK seconds of what is waiting and BLEEP AHEAD of what comes; DUMP covers everything waiting. Automatic keyword spotting: the detector interface is built in, but no licence-clean offline model ships with this release, so the hotkey is the detector.", i18n.lang)
                RowLayout { spacing: 6
                    SKey { label: page.a.on ? "DELAY ON" : "DELAY OFF"; on: page.a.on ?? false; onColor: Theme.emerald; enabledKey: page.d.on ?? false; onClicked: studio.setAir(!page.a.on, page.a.delaySec ?? 3) }
                    SKey { objectName: "bleepKey"; label: "BLEEP"; onColor: Theme.danger; on: true; enabledKey: page.a.on ?? false; onClicked: studio.bleep() }
                    SKey { label: "DUMP"; onColor: Theme.danger; enabledKey: page.a.on ?? false; onClicked: studio.dump() }
                    SKey { label: (page.a.sound ?? 0) < 0.5 ? "SOUND: TONE" : "SOUND: SILENCE"; enabledKey: page.a.on ?? false; onClicked: studio.setAirParam("sound", (page.a.sound ?? 0) < 0.5 ? 1 : 0) } }
                SRow { Layout.fillWidth: true; label: "DELAY"; from: 1; to: 5; value: page.a.delaySec ?? 3; valueText: (page.a.delaySec ?? 3).toFixed(1) + " s"; enabled: page.d.on ?? false; onMoved: (x) => studio.setAir(page.a.on ?? false, x) }
                SRow { Layout.fillWidth: true; label: "BLEEP BACK"; value: page.a.back ?? 0.33; valueText: page.a.backText ?? ""; enabled: page.a.on ?? false; onMoved: (x) => studio.setAirParam("back", x) }
                SRow { Layout.fillWidth: true; label: "BLEEP AHEAD"; value: page.a.ahead ?? 0.25; valueText: page.a.aheadText ?? ""; enabled: page.a.on ?? false; onMoved: (x) => studio.setAirParam("ahead", x) }
                Text { text: i18n.t("bleeped so far: ", i18n.lang) + (page.a.bleeped ?? 0).toFixed(1) + " s"; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 9 }
            }
            Panel {
                Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; title: i18n.t("MIX-MINUS MATRIX", i18n.lang)
                subtitle: i18n.t("Each member's feed is everyone but that member (callers, co-hosts, a remote guest: no echo of their own voice). One sum and one subtraction per member, SIMD-accelerated (vectorised loops on the processor). Route a feed to an output here or on ROUTING.", i18n.lang)
                Repeater {
                    model: 8
                    delegate: RowLayout { spacing: 6; Layout.fillWidth: true
                        readonly property var m: page.mm[index] ?? ({strip: -1, db: 0, output: -1})
                        Text { text: i18n.t("FEED ", i18n.lang) + (index + 1); color: Theme.amber; font.family: Theme.mono; font.pixelSize: 9; font.bold: true; Layout.preferredWidth: 56 }
                        SKey { label: "-"; implicitWidth: 26; onClicked: studio.setMixMinus(index, Math.max(-1, m.strip - 1), m.db) }
                        Text { text: m.strip < 0 ? i18n.t("no member", i18n.lang) : i18n.t("strip ", i18n.lang) + (m.strip + 1) + " " + i18n.t(engine.stripState[m.strip] ? (engine.stripState[m.strip].name ?? "") : "", i18n.lang); color: m.strip < 0 ? Theme.dim : Theme.ink; font.family: Theme.mono; font.pixelSize: 9; Layout.preferredWidth: 130; elide: Text.ElideRight }
                        SKey { label: "+"; implicitWidth: 26; onClicked: studio.setMixMinus(index, Math.min(engine.strips - 1, m.strip + 1), m.db) }
                        MSlider { Layout.fillWidth: true; from: -60; to: 10; value: m.db; enabled: m.strip >= 0; onMoved: studio.setMixMinus(index, m.strip, value) }
                        SKey { label: m.output < 0 ? "OUT -" : "OUT " + (m.output + 1); implicitWidth: 62; enabledKey: m.strip >= 0; onClicked: studio.routeMixMinus(index, m.output + 1 >= 16 ? -1 : m.output + 1) } }
                }
            }
            Panel {
                Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; title: i18n.t("PRESENCE (CAMERA) · OFF BY DEFAULT", i18n.lang)
                subtitle: i18n.t("Privacy: when on, the camera's picture is scaled down to 64 x 48 dots about four times a second, read once for motion and a face-coloured area, and dropped. No picture is stored, recorded, shown or sent anywhere. Nobody is identified. When nobody is seen for AWAY seconds the microphone strip is muted, and unmuted when you are back.", i18n.lang)
                RowLayout { spacing: 6
                    SKey { label: page.pr.on ? "PRESENCE ON" : "PRESENCE OFF"; on: page.pr.on ?? false; onColor: Theme.emerald; enabledKey: page.pr.available ?? false; onClicked: studio.setPresence(!page.pr.on, page.pr.strip ?? 0, page.pr.awaySec ?? 20) }
                    Text { text: !(page.pr.available ?? false) ? i18n.t("This build has no camera support (an optional build with Qt Multimedia adds it); nothing uses the camera.", i18n.lang) : (page.pr.present ? i18n.t("someone is here", i18n.lang) : i18n.t("away", i18n.lang)) + (page.pr.muted ? i18n.t(" · microphone muted", i18n.lang) : ""); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9; wrapMode: Text.WordWrap; Layout.fillWidth: true } }
                SRow { Layout.fillWidth: true; label: "AWAY AFTER"; from: 5; to: 120; value: page.pr.awaySec ?? 20; valueText: Math.round(page.pr.awaySec ?? 20) + " s"; enabled: page.pr.available ?? false; onMoved: (x) => studio.setPresence(page.pr.on ?? false, page.pr.strip ?? 0, x) }
                RowLayout { Text { text: i18n.t("MICROPHONE", i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9 } StripPick { Layout.fillWidth: true; count: Math.min(engine.strips, 8); strip: page.pr.strip ?? 0; onPicked: (s) => studio.setPresence(page.pr.on ?? false, s, page.pr.awaySec ?? 20) } }
            }
        }
    }
}
