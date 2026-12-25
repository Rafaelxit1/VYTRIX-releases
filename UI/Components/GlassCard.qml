import QtQuick
import Vytrix.UI

// Cartão Liquid Glass subtil: enchimento translúcido, borda fina e texto legível.
Item {
    id: root

    default property alias content: holder.data
    property real radius: Theme.radius
    property real padding: Theme.cardPadding
    property bool hoverable: true
    readonly property bool hovered: hover.hovered

    implicitWidth: 280
    implicitHeight: 120

    Rectangle {
        id: body
        anchors.fill: parent
        radius: root.radius
        color: Theme.glassFill
        border.width: 1
        border.color: (root.hoverable && root.hovered) ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, Theme.dark ? 0.42 : 0.34) : Theme.glassBorder
        Behavior on border.color {
            ColorAnimation {
                duration: Theme.fast
            }
        }
    }

    HoverHandler {
        id: hover
    }

    Item {
        id: holder
        anchors.fill: parent
        anchors.margins: root.padding
    }
}
