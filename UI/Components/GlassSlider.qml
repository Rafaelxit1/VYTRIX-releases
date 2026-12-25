import QtQuick
import Vytrix.UI

Item {
    id: root

    property real value: 0.5     // 0..1 (definido de fora)
    signal moved(real newValue)

    implicitWidth: 200
    implicitHeight: 28

    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: 7
        radius: 4
        color: Theme.chip
        border.width: 1
        border.color: Theme.glassBorder

        Rectangle {
            width: knob.x + knob.width / 2
            height: parent.height
            radius: 3
            color: Theme.accent
        }
    }

    Rectangle {
        id: knob
        width: 22
        height: 22
        radius: 11
        anchors.verticalCenter: parent.verticalCenter
        x: root.value * (root.width - width)
        color: "white"
        border.width: 1
        border.color: Theme.glassBorderHot
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        function update(mx) {
            var v = (mx - knob.width / 2) / (root.width - knob.width)
            root.moved(Math.max(0, Math.min(1, v)))
        }
        onPressed: (m) => update(m.x)
        onPositionChanged: (m) => { if (pressed) update(m.x) }
    }
}
