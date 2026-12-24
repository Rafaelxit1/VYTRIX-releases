import QtQuick
import QtQuick.Controls
import Vytrix.UI

Item {
    id: root

    property string icon: "\uE80F"
    property string label: ""
    property bool selected: false
    property bool expanded: true
    signal clicked()

    implicitHeight: 48

    Rectangle {
        anchors.fill: parent
        radius: 14
        color: root.selected ? Theme.soft(Theme.accent, Theme.dark ? 0.20 : 0.16)
             : mouse.containsMouse ? Theme.chip
             : "transparent"
        border.width: root.selected ? 1 : 0
        border.color: Theme.soft(Theme.accent, 0.5)

        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }

    // Indicador de seleção
    Rectangle {
        width: 3
        height: root.selected ? 22 : 0
        radius: 2
        anchors.left: parent.left
        anchors.leftMargin: 2
        anchors.verticalCenter: parent.verticalCenter
        color: Theme.accent
        Behavior on height { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
    }

    Text {
        id: glyph
        width: 48
        height: parent.height
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: root.icon
        font.family: Theme.iconFont
        font.pixelSize: 18
        color: root.selected ? Theme.accent : Theme.text
    }

    Text {
        anchors.left: glyph.right
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        text: root.label
        elide: Text.ElideRight
        font.pixelSize: Theme.fsLabel
        font.weight: root.selected ? Font.DemiBold : Font.Normal
        color: root.selected ? Theme.text : Theme.textDim
        opacity: root.expanded ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
    }

    Accessible.role: Accessible.Button
    Accessible.name: root.label
    Accessible.selected: root.selected
    ToolTip.visible: !root.expanded && mouse.containsMouse
    ToolTip.text: root.label
    ToolTip.delay: 400

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
