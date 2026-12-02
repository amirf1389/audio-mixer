// 1.28 STUDIO pages: pick one strip (its number and name)
import QtQuick
import QtQuick.Layouts
import AmixOS

Flow {
    id: f
    property int strip: 0
    property int count: Math.min(engine.strips, 24)
    signal picked(int s)
    spacing: 4
    Repeater {
        model: f.count
        delegate: Rectangle { implicitWidth: 74; implicitHeight: 24; radius: 5
            readonly property var st: engine.stripState[index]
            color: f.strip === index ? Theme.cyan : Theme.ov(0.06)
            Text { anchors.centerIn: parent; width: parent.width - 6; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: (index + 1) + " " + i18n.t(st ? (st.name ?? "") : "", i18n.lang); color: f.strip === index ? "#000" : Theme.muted; font.family: Theme.mono; font.pixelSize: 8; font.bold: true }
            MouseArea { anchors.fill: parent; onClicked: { f.strip = index; f.picked(index) } } }
    }
}
