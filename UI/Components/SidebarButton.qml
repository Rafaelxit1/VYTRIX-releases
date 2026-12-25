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

    implicitHeight: 46
    scale: mouse.pressed ? 0.98 : 1
    Behavior on scale { NumberAnimation { duration: Theme.pressMs; easing.type: Easing.OutCubic } }

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusMd
        color: root.selected ? Theme.soft(Theme.accent, Theme.dark ? 0.24 : 0.16)
             : mouse.containsMouse ? Theme.chip
             : "transparent"
        border.width: (root.selected || mouse.containsMouse) ? 1 : 0
        border.color: root.selected ? Theme.soft(Theme.accent, 0.55) : Theme.glassBorderHot

        Behavior on color { ColorAnimation { duration: Theme.fast } }
        Behavior on border.color { ColorAnimation { duration: Theme.fast } }
    }

    // Indicador de seleção
    Rectangle {
        width: 3
        height: root.selected ? 20 : 0
        radius: 2
        anchors.left: parent.left
        anchors.leftMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        color: Theme.accent
        Behavior on height { NumberAnimation { duration: Theme.normal; easing.type: Theme.easeOut } }
    }

    Text {
        id: glyph
        width: 46
        height: parent.height
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: root.icon
        font.family: Theme.iconFont
        font.pixelSize: 17
        color: root.selected ? Theme.accent : (mouse.containsMouse ? Theme.text : Theme.textDim)
        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }

    Text {
        anchors.left: glyph.right
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        text: root.label
        elide: Text.ElideRight
        font.pixelSize: Theme.fsLabel
        font.weight: root.selected ? Font.DemiBold : Font.Medium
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
        preventStealing: false
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
