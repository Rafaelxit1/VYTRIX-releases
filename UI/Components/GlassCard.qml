import QtQuick
import Vytrix.UI

// Cartão Liquid Glass: vidro translúcido, brilho no topo, borda luminosa e sombra suave.
Item {
    id: root

    default property alias content: holder.data
    property real radius: Theme.radius
    property real padding: 20
    property bool hoverable: true
    readonly property bool hovered: hover.hovered
    scale: root.hoverable && root.hovered && Theme.animations ? 1.006 : 1.0
    Behavior on scale { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic } }

    implicitWidth: 280
    implicitHeight: 120

    // Sombra
    Rectangle {
        anchors.fill: body
        anchors.topMargin: 8
        anchors.leftMargin: 2
        anchors.rightMargin: 2
        anchors.bottomMargin: -4
        radius: root.radius
        color: Theme.shadow
        opacity: 0.35
    }

    // Corpo de vidro
    Rectangle {
        id: body
        anchors.fill: parent
        radius: root.radius
        color: Theme.glassFill
        border.width: 1
        border.color: (root.hoverable && root.hovered) ? Theme.glassBorderHot : Theme.glassBorder

        Behavior on border.color { ColorAnimation { duration: Theme.fast } }

        // Reflexo de luz no topo
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: root.radius - 1
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.glassSheen }
                GradientStop { position: 0.22; color: Theme.glassSheenClear }
                GradientStop { position: 0.72; color: Theme.glassSheenClear }
                GradientStop { position: 1.0; color: Theme.dark ? Qt.rgba(0.35, 0.4, 0.62, 0.025) : Qt.rgba(0.2, 0.28, 0.48, 0.035) }
            }
        }
    }

    HoverHandler { id: hover }

    Item {
        id: holder
        anchors.fill: parent
        anchors.margins: root.padding
    }
}
