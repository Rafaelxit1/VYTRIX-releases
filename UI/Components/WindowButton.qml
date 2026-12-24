import QtQuick
import Vytrix.UI

Item {
    id: root

    property string glyph: "\uE921"
    property color hoverColor: Theme.chip
    signal clicked()

    implicitWidth: 46
    implicitHeight: 32

    Rectangle {
        anchors.fill: parent
        radius: 8
        color: mouse.containsMouse ? root.hoverColor : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }

    Text {
        anchors.centerIn: parent
        text: root.glyph
        font.family: Theme.iconFont
        font.pixelSize: 11
        color: Theme.text
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onClicked: root.clicked()
    }
}
