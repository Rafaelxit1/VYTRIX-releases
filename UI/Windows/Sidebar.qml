import QtQuick
import Vytrix.UI

// Sidebar dinâmica: expande/recolhe com animação.
Item {
    id: root

    property int current: 0
    property bool expanded: true
    signal selected(int index)

    width: expanded ? Theme.sidebarWide : Theme.sidebarNarrow
    Behavior on width { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }

    // page = índice no StackLayout do Main.qml (a ordem visual é independente).
    readonly property var items: [
        { icon: "\uE80F", label: "Início", page: 0 },
        { icon: "\uE968", label: "Internet", page: 1 },
        { icon: "\uE945", label: "Tweaks", page: 2 },
        { icon: "\uE7FC", label: "Jogos", page: 3 },
        { icon: "\uE7F4", label: "Sistema", page: 4 },
        { icon: "\uE74E", label: "Manutenção", page: 5 },
        { icon: "\uE713", label: "Definições", page: 6 }
    ]

    // Painel de vidro
    Rectangle {
        anchors.fill: parent
        anchors.margins: 12
        radius: Theme.radius + 4
        color: Theme.glassFill
        border.width: 1
        border.color: Theme.glassBorder

        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: parent.radius - 1
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.glassSheen }
                GradientStop { position: 0.35; color: Theme.glassSheenClear }
            }
        }
    }

    Item {
        anchors.fill: parent
        anchors.margins: 24

        // Logo + recolher
        Item {
            id: header
            width: parent.width
            height: 58

            Text {
                text: "V"
                width: 48
                height: parent.height
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                font.pixelSize: 26
                font.weight: Font.Black
                color: Theme.accent
            }
            Text {
                x: 48
                anchors.verticalCenter: parent.verticalCenter
                text: "VYTRIX"
                font.pixelSize: 17
                font.weight: Font.Bold
                font.letterSpacing: 3
                color: Theme.text
                opacity: root.expanded ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: Theme.fast } }
            }
        }

        Flickable {
            id: navFlick
            anchors.top: header.bottom
            anchors.topMargin: 12
            anchors.bottom: bottomColumn.top
            anchors.bottomMargin: 8
            width: parent.width
            clip: true
            contentHeight: navColumn.implicitHeight
            boundsBehavior: Flickable.StopAtBounds

        Column {
            id: navColumn
            width: parent.width
            spacing: 6

            Repeater {
                model: root.items.slice(0, 6)
                delegate: SidebarButton {
                    required property int index
                    required property var modelData
                    width: parent.width
                    icon: modelData.icon
                    label: modelData.label
                    expanded: root.expanded
                    selected: root.current === modelData.page
                    onClicked: root.selected(modelData.page)
                }
            }
        }
        }

        Column {
            id: bottomColumn
            anchors.bottom: parent.bottom
            width: parent.width
            spacing: 6

            SidebarButton {
                width: parent.width
                icon: root.items[6].icon
                label: root.items[6].label
                expanded: root.expanded
                selected: root.current === 6
                onClicked: root.selected(6)
            }
            SidebarButton {
                width: parent.width
                icon: root.expanded ? "\uE76B" : "\uE76C"
                label: root.expanded ? "Recolher" : "Expandir"
                expanded: root.expanded
                onClicked: root.expanded = !root.expanded
            }
        }
    }
}
