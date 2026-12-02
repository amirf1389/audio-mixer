// 1.28 STUDIO pages: a flat key with a text label (no icons, no logos); lit in its colour when on
import QtQuick
import AmixOS

Rectangle {
    id: k
    property string label: ""
    property bool on: false
    property color onColor: Theme.amber
    property bool enabledKey: true
    signal clicked()
    signal pressed()
    signal released()
    implicitWidth: Math.max(64, t.implicitWidth + 18); implicitHeight: 28; radius: 7
    color: !enabledKey ? Theme.ov(0.04) : on ? onColor : Theme.ov(0.07)
    border.color: on ? onColor : Theme.line
    Text { id: t; anchors.centerIn: parent; text: i18n.t(k.label, i18n.lang); color: !k.enabledKey ? Theme.dim : k.on ? "#000" : Theme.ink; font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
    MouseArea { anchors.fill: parent; enabled: k.enabledKey; cursorShape: Qt.PointingHandCursor; onClicked: k.clicked(); onPressed: k.pressed(); onReleased: k.released(); onCanceled: k.released() }
}
