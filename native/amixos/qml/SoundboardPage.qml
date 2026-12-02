// SOUNDBOARD (1.28): 12 pads on one page, each with its own sound (an audio file, a built-in sample or a sound effect), GAIN and PLAY MODE
// (ONE-SHOT, LOOP, HOLD). The pads play on a SOUNDBOARD strip of their own (fader, mute, sends, STREAM / MONITOR), keys 1-9 play pads 1-9.
// The MEDIA PLAYER gets a MEDIA strip of its own the same way.
import QtQuick
import AmixOS
import QtQuick.Controls
import QtQuick.Layouts

Flickable {
    id: page
    objectName: "soundboardPage"
    property int sel: 0
    readonly property var pads: { studio.tick; return studio.pads() }
    readonly property var st: { studio.tick; return studio.strips() }
    readonly property var modes: ["ONE-SHOT", "LOOP", "HOLD"]
    contentHeight: col.implicitHeight + 24; clip: true
    focus: visible
    Keys.onPressed: (e) => { const k = e.key - Qt.Key_1; if (k >= 0 && k < 9 && !e.isAutoRepeat) { studio.press(k); e.accepted = true } }
    Keys.onReleased: (e) => { const k = e.key - Qt.Key_1; if (k >= 0 && k < 9 && !e.isAutoRepeat) { studio.release(k); e.accepted = true } }
    property var dlg: null   // the system file picker, made only where Qt has QtQuick.Dialogs
    property string note: ""
    function pickFile() { if (!dlg) { try { dlg = Qt.createQmlObject('import QtQuick.Dialogs; FileDialog { }', page, "padDialog"); dlg.title = i18n.t("Sound for the pad", i18n.lang); dlg.nameFilters = [i18n.t("Audio files", i18n.lang) + " (*.wav *.flac *.mp3 *.ogg *.aiff *.aif *.m4a)"]; dlg.accepted.connect(function () { page.note = studio.setPadSource(page.sel, dlg.selectedFile.toString(), "") ? "" : i18n.t("That file is not an audio file this program reads.", i18n.lang) }) } catch (e) { page.note = i18n.t("No file dialog here.", i18n.lang); return } } dlg.open() }
    ColumnLayout {
        id: col; width: parent.width - 20; x: 10; y: 10; spacing: 10
        Panel {
            Layout.fillWidth: true; title: i18n.t("SOUNDBOARD", i18n.lang)
            subtitle: i18n.t("Click or hold a pad; keys 1 to 9 play pads 1 to 9 while this page is open. The pads play on their own SOUNDBOARD strip, so its fader, mute, sends and the STREAM / MONITOR mixes apply.", i18n.lang)
            RowLayout { spacing: 6
                SKey { label: page.st.board >= 0 ? "SOUNDBOARD STRIP " + (page.st.board + 1) : "ADD SOUNDBOARD STRIP"; on: page.st.board >= 0; onColor: Theme.emerald; onClicked: studio.setBoardStrip(page.st.board < 0) }
                SKey { label: page.st.media >= 0 ? "MEDIA PLAYER STRIP " + (page.st.media + 1) : "ADD MEDIA PLAYER STRIP"; on: page.st.media >= 0; onColor: Theme.emerald; onClicked: studio.setMediaStrip(page.st.media < 0) }
                SKey { label: "STOP ALL"; onColor: Theme.danger; onClicked: studio.stopPads() }
                Item { Layout.fillWidth: true }
                Text { text: page.st.board < 0 ? i18n.t("no SOUNDBOARD strip yet: the pads are silent until one is added", i18n.lang) : i18n.t("the media player plays at 100 % into its strip; the strip's fader sets its level", i18n.lang); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 } }
            GridLayout {
                Layout.fillWidth: true; columns: 4; columnSpacing: 8; rowSpacing: 8
                Repeater {
                    model: page.pads
                    delegate: Rectangle {
                        Layout.fillWidth: true; implicitHeight: 92; radius: 10
                        color: modelData.playing ? Qt.rgba(0.204, 0.827, 0.6, 0.35) : (page.sel === index ? Qt.rgba(0.984, 0.749, 0.141, 0.16) : Theme.ov(0.06))
                        border.color: page.sel === index ? Theme.amber : (modelData.loaded ? Theme.line : Theme.lineSoft); border.width: page.sel === index ? 2 : 1
                        ColumnLayout { anchors.fill: parent; anchors.margins: 8; spacing: 3
                            RowLayout { Text { text: modelData.key !== "" ? i18n.t("KEY ", i18n.lang) + modelData.key : i18n.t("PAD ", i18n.lang) + (index + 1); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 8 } Item { Layout.fillWidth: true } Text { text: i18n.t(page.modes[modelData.mode], i18n.lang); color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } }
                            Text { Layout.fillWidth: true; text: modelData.loaded ? i18n.t(modelData.name ?? "", i18n.lang) : i18n.t("empty", i18n.lang); color: modelData.loaded ? Theme.ink : Theme.dim; font.family: Theme.mono; font.pixelSize: 12; font.bold: true; elide: Text.ElideRight }
                            Text { text: modelData.loaded ? modelData.seconds.toFixed(1) + " s · " + (modelData.gainDb > 0 ? "+" : "") + modelData.gainDb.toFixed(1) + " dB" : ""; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8 }
                            Item { Layout.fillHeight: true } }
                        MouseArea { anchors.fill: parent; onPressed: { page.sel = index; page.forceActiveFocus(); studio.press(index) } onReleased: studio.release(index); onCanceled: studio.release(index) }
                    }
                }
            }
        }
        Panel {
            Layout.fillWidth: true; title: i18n.t("PAD ", i18n.lang) + (page.sel + 1)
            readonly property var p: page.pads[page.sel] ?? ({})
            RowLayout { spacing: 6
                SKey { label: "LOAD FILE"; onClicked: page.pickFile() }
                SKey { label: "BUILT-IN SAMPLE"; onClicked: studio.setPadSource(page.sel, "sample:" + (page.sel + 1), "") }
                SKey { label: "EMPTY"; onClicked: studio.setPadSource(page.sel, "", "") }
                Item { Layout.preferredWidth: 20 }
                Repeater { model: page.modes; delegate: SKey { label: modelData; on: (page.pads[page.sel] ?? {}).mode === index; onColor: Theme.cyan; onClicked: studio.setPadMode(page.sel, index) } }
                Text { text: page.note; color: Theme.danger; font.family: Theme.mono; font.pixelSize: 9 } }
            SRow { Layout.fillWidth: true; label: "PAD GAIN"; from: -40; to: 12; value: (page.pads[page.sel] ?? {}).gainDb ?? 0; valueText: ((page.pads[page.sel] ?? {}).gainDb ?? 0).toFixed(1) + " dB"; onMoved: (x) => studio.setPadGain(page.sel, x) }
        }
    }
}
