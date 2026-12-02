// 1.28 STUDIO pages: a label, a slider and the value as text
import QtQuick
import QtQuick.Layouts
import AmixOS

RowLayout {
    id: r
    property string label: ""
    property real from: 0
    property real to: 1
    property real value: 0
    property string valueText: ""
    property color tint: Theme.accent
    signal moved(real v)
    spacing: 8
    Text { text: i18n.t(r.label, i18n.lang); color: Theme.muted; font.family: Theme.mono; font.pixelSize: 9; Layout.preferredWidth: 110; elide: Text.ElideRight }
    MSlider { Layout.fillWidth: true; from: r.from; to: r.to; value: r.value; tint: r.tint; onMoved: r.moved(value) }
    Text { text: r.valueText; color: Theme.ink; font.family: Theme.mono; font.pixelSize: 9; Layout.preferredWidth: 90; horizontalAlignment: Text.AlignRight }
}
