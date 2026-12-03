// SRT: the main mix out and a stereo stream in over SRT (Secure Reliable Transport, https://github.com/Haivision/srt): reliable over the
// internet, with a set delay, and encrypted when a passphrase is typed. The transport is the "AmF X1 SRT" extension next to the console.
// Each direction is a CALLER (connects to an address) or a LISTENER (waits on a port); one end of a link is the caller, the other the listener.
import QtQuick
import AmixOS
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: panel
    objectName: "srtPanel"
    function t(s) { return i18n.t(s, i18n.lang) }
    component Head: Text { color: Theme.ink; font.family: Theme.mono; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.5 }
    component Note: Text { Layout.fillWidth: true; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7; wrapMode: Text.WordWrap }
    component Lab: Text { Layout.preferredWidth: 92; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 8 }
    component Val: Text { color: Theme.cyan; font.family: Theme.mono; font.pixelSize: 8 }
    component Btn: Rectangle { property string label; property bool on: false; property color onColor: Theme.amber; signal clicked(); implicitWidth: Math.max(34, bl.implicitWidth + 14); implicitHeight: 22; radius: 8; gradient: Gradient { GradientStop { position: 0; color: on ? Theme.btnTop(onColor) : Theme.ov(0.11) } GradientStop { position: 1; color: on ? Theme.btnBottom(onColor) : Theme.ov(0.08) } } color: on ? onColor : Theme.ov(0.07); border.color: on ? onColor : Theme.line
        Rectangle { anchors.fill: parent; anchors.margins: 1; radius: Math.max(0, parent.radius - 1); color: "transparent"; border.width: 1; border.color: Qt.rgba(1, 1, 1, parent.on ? 0.30 : 0.07) }
        Text { id: bl; anchors.centerIn: parent; text: panel.t(parent.label); color: parent.on ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true } MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: parent.clicked() } }
    component Card: Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; radius: Theme.radius; color: Theme.card; border.color: Theme.line; clip: true }
    function stateText(on, st) { return !on ? t("OFF") : st.state === 2 ? t("CONNECTED") : t("WAITING") }
    function stateColor(on, st) { return !on ? Theme.dim : st.state === 2 ? Theme.emerald : Theme.amber }

    // ONE DIRECTION: everything about it is a property name on `srt` with the prefix tx / rx
    component Side: Card { id: side
        property string pre: "tx"; property bool sending: pre === "tx"
        readonly property bool on: sending ? srt.txOn : srt.rxOn
        readonly property var st: sending ? srt.txStats : srt.rxStats
        readonly property bool listener: srt[pre + "Listener"]
        readonly property string passWhy: srt.passphraseProblem(srt[pre + "Passphrase"])
        border.color: on ? panel.stateColor(true, st) : Theme.line
        ColumnLayout { anchors.fill: parent; anchors.margins: 12; spacing: 7
            RowLayout { spacing: 8
                Head { text: side.sending ? panel.t("SEND · SRT") : panel.t("RECEIVE · SRT") }
                Text { objectName: side.pre + "SrtState"; text: panel.stateText(side.on, side.st); color: panel.stateColor(side.on, side.st); font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
                Item { Layout.fillWidth: true }
                Btn { objectName: side.pre + "SrtBtn"; label: side.on ? "STOP" : "START"; on: true; onColor: side.on ? Theme.danger : Theme.emerald; opacity: srt.available ? 1 : 0.4
                    onClicked: side.sending ? (srt.txOn ? srt.stopSend() : srt.startSend()) : (srt.rxOn ? srt.stopReceive() : srt.startReceive()) } }
            Note { text: side.sending ? panel.t("The main mix (left, right) as one stream. The other end receives it: another AmF X1, or a program that opens an SRT address.")
                                      : panel.t("One stereo stream from the other end, on network channels 15 and 16, patched to two strips next to each other.") }
            RowLayout { spacing: 4; Lab { text: panel.t("THIS END") }
                Btn { objectName: side.pre + "SrtCaller"; label: "CALLER"; on: !side.listener; onColor: Theme.cyan; onClicked: if (!side.on) srt[side.pre + "Listener"] = false }
                Btn { objectName: side.pre + "SrtListener"; label: "LISTENER"; on: side.listener; onColor: Theme.cyan; onClicked: if (!side.on) srt[side.pre + "Listener"] = true }
                Note { text: side.listener ? panel.t("waits on the port; the other end calls this computer (the port must be open to it)") : panel.t("connects to the other end's address and port") } }
            RowLayout { spacing: 6; Lab { text: side.listener ? panel.t("PORT (UDP)") : panel.t("ADDRESS : PORT") }
                Field { objectName: side.pre + "SrtHost"; visible: !side.listener; Layout.fillWidth: true; enabled: !side.on; text: srt[side.pre + "Host"]; placeholderText: panel.t("the other end: name or IP address"); onEditingFinished: srt[side.pre + "Host"] = text }
                Field { objectName: side.pre + "SrtPort"; implicitWidth: 62; enabled: !side.on; text: srt[side.pre + "Port"]; inputMethodHints: Qt.ImhDigitsOnly; onEditingFinished: srt[side.pre + "Port"] = parseInt(text) || 9000 }
                Item { visible: side.listener; Layout.fillWidth: true } }
            RowLayout { spacing: 4; Lab { text: panel.t("FORMAT") }
                Btn { objectName: side.pre + "SrtFmtLink"; label: "AmF X1 LINK"; on: srt[side.pre + "Format"] === 0; onClicked: if (!side.on) srt[side.pre + "Format"] = 0 }
                Btn { objectName: side.pre + "SrtFmtTs"; label: "MPEG-TS"; on: srt[side.pre + "Format"] === 1; onClicked: if (!side.on) srt[side.pre + "Format"] = 1 } }
            Note { text: srt[side.pre + "Format"] === 0 ? panel.t("AmF X1 LINK: 24-bit sound without an encoder, at the mixer's own rate, for another AmF X1. Other programs cannot read it.")
                         : (side.sending ? panel.t("MPEG-TS: a transport stream with 24-bit PCM (SMPTE 302M) at 48 kHz, as programs built on ffmpeg open it. Run the mixer at 48 kHz.")
                                         : panel.t("MPEG-TS: plays a transport stream whose audio is PCM (SMPTE 302M, 48 kHz). AAC, MP2 and AC-3 audio are recognised and named here, but not played: no decoder is built in.")) }
            RowLayout { spacing: 4; Lab { text: panel.t("LATENCY") }
                Repeater { model: [30, 60, 120, 250, 500, 1000]; delegate: Btn { label: modelData + " ms"; on: srt[side.pre + "Latency"] === modelData; onClicked: if (!side.on) srt[side.pre + "Latency"] = modelData } } }
            Note { text: panel.t("The time SRT has to send a lost packet again: about 4 times the round trip. 30 ms on a wired local network, 120 ms or more over the internet. Both ends use the larger of their two values.") }
            RowLayout { spacing: 6; Lab { text: panel.t("PASSPHRASE") }
                Field { objectName: side.pre + "SrtPass"; Layout.fillWidth: true; enabled: !side.on; echoMode: TextInput.Password; text: srt[side.pre + "Passphrase"]; placeholderText: panel.t("empty = not encrypted"); onTextEdited: srt[side.pre + "Passphrase"] = text } }
            Text { objectName: side.pre + "SrtPassNote"; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.family: Theme.mono; font.pixelSize: 7
                color: side.passWhy !== "" ? Theme.danger : srt[side.pre + "Passphrase"] === "" ? Theme.amber : Theme.emerald
                text: side.passWhy !== "" ? side.passWhy : srt[side.pre + "Passphrase"] === "" ? panel.t("No passphrase: the sound travels in clear. Type the same passphrase at both ends to encrypt it (AES-128).")
                      : panel.t("Encrypted (AES-128). The same passphrase is typed at the other end. It is kept in memory only: type it again after a restart.") }
            RowLayout { visible: !side.listener; spacing: 6; Lab { text: panel.t("STREAM ID") }
                Field { Layout.fillWidth: true; enabled: !side.on; text: srt[side.pre + "StreamId"]; placeholderText: panel.t("optional: only when the other end's server asks for one"); onEditingFinished: srt[side.pre + "StreamId"] = text } }
            RowLayout { visible: !side.sending; spacing: 4; Lab { text: panel.t("TO STRIPS") }
                Btn { label: "NOT PATCHED"; on: srt.rxStrip === 0; onClicked: srt.rxStrip = 0 }
                Repeater { model: [1, 3, 5, 7, 9, 11, 13, 15]; delegate: Btn { label: modelData + "-" + (modelData + 1); on: srt.rxStrip === modelData; onColor: Theme.cyan; onClicked: srt.rxStrip = modelData } } }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
            GridLayout { columns: 4; columnSpacing: 10; rowSpacing: 3
                Lab { text: panel.t("OTHER END") } Val { text: side.st.peer || "-" }
                Lab { text: panel.t("ROUND TRIP") } Val { text: side.st.state === 2 ? (side.st.rttMs || 0).toFixed(1) + " ms" : "-" }
                Lab { text: side.sending ? panel.t("SENDING") : panel.t("ARRIVING") } Val { text: side.st.state === 2 ? (side.st.mbps || 0).toFixed(2) + " Mbit/s" + (side.st.rate ? " · " + side.st.rate + " Hz · " + side.st.bits + " bit" : "") : "-" }
                Lab { text: panel.t("PACKETS LOST") } Val { text: side.on ? (side.st.lost || 0) + "  (" + (side.st.lossPct || 0).toFixed(2) + " %)" : "-"; color: (side.st.lost || 0) > 0 ? Theme.amber : Theme.cyan }
                Lab { text: panel.t("TOO LATE") } Val { text: side.on ? String(side.st.dropped || 0) : "-"; color: (side.st.dropped || 0) > 0 ? Theme.amber : Theme.cyan }
                Lab { text: side.sending ? panel.t("WAITING TO GO") : panel.t("BUFFER") } Val { text: side.st.state === 2 ? (side.st.bufferMs || 0).toFixed(0) + " ms" + (side.sending ? "" : " · " + panel.t("ran dry ") + (side.st.underruns || 0)) : "-" } }
            Text { objectName: side.pre + "SrtNote"; visible: (side.st.note || "") !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: side.st.note || ""; color: Theme.amber; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
            Item { Layout.fillHeight: true } } }

    ColumnLayout {
        anchors.fill: parent; spacing: 8
        Rectangle { visible: !srt.available; Layout.fillWidth: true; implicitHeight: 30; radius: 7; color: Theme.ov(0.06); border.color: Theme.amber
            Text { objectName: "srtMissing"; anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; color: Theme.amber; font.family: Theme.mono; font.pixelSize: 8; font.bold: true
                text: panel.t("The SRT extension (AmF X1 SRT) is not installed next to the console: this page is shown, but nothing can be started.") } }
        Rectangle { visible: srt.message !== ""; Layout.fillWidth: true; implicitHeight: 26; radius: 7; color: Theme.ov(0.06); border.color: Theme.danger
            Text { objectName: "srtMessage"; anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10; verticalAlignment: Text.AlignVCenter; text: srt.message; color: Theme.danger; font.family: Theme.mono; font.pixelSize: 8; elide: Text.ElideRight } }
        RowLayout { Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
            Side { pre: "tx" }
            Side { pre: "rx" } }
        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 7
            text: panel.t("SRT by Haivision and the SRT Alliance (github.com/Haivision/srt, MPL-2.0), with Mbed TLS for the encryption (Apache-2.0); both are inside the extension only.") + (srt.version !== "" ? "  " + srt.version : "") }
    }
}
