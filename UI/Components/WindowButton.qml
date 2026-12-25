import QtQuick
import Vytrix.UI

Item {
    id: root

    property string glyph: "\uE921"
    property color hoverColor: Theme.chip
    signal clicked()

    implicitWidth: 44
    implicitHeight: 32

    Rectangle {
        anchors.fill: parent
        radius: 9
        color: mouse.containsMouse ? root.hoverColor : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.fast } }
        scale: mouse.pressed ? 0.94 : 1
        Behavior on scale { NumberAnimation { duration: Theme.pressMs; easing.type: Theme.easeOut } }
    }

    Text {
        anchors.centerIn: parent
        text: root.glyph
        font.family: Theme.iconFont
        font.pixelSize: 11
        color: mouse.containsMouse && root.hoverColor === Theme.danger ? "#ffffff" : Theme.text
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
