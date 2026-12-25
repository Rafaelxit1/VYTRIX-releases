import QtQuick
import QtQuick.Controls as Controls
import Vytrix.UI

// Sidebar dinâmica: expande/recolhe com animação.
Item {
    id: root

    property int current: 0
    property bool expanded: true
    signal selected(int index)

    width: expanded ? Theme.sidebarWide : Theme.sidebarNarrow
    Behavior on width {
        NumberAnimation {
            duration: Theme.normal
            easing.type: Theme.easeOut
        }
    }

    // page = índice no StackLayout do Main.qml (a ordem visual é independente).
    readonly property var items: [
        {
            icon: "\uE80F",
            label: "Início",
            page: 0
        },
        {
            icon: "\uE968",
            label: "Internet",
            page: 1
        },
        {
            icon: "\uE945",
            label: "Tweaks",
            page: 2
        },
        {
            icon: "\uE7FC",
            label: "Jogos",
            page: 3
        },
        {
            icon: "\uE7F4",
            label: "Sistema",
            page: 4
        },
        {
            icon: "\uE74E",
            label: "Manutenção",
            page: 5
        },
        {
            icon: "\uE713",
            label: "Definições",
            page: 6
        }
    ]

    Rectangle {
        anchors.fill: parent
        color: Theme.glassFillStrong
        Rectangle {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 1
            color: Theme.glassBorder
        }
    }

    Item {
        anchors.fill: parent
        anchors.margins: 22

        // Logo + recolher
        Item {
            id: header
            width: parent.width
            height: 56

            Rectangle {
                id: mark
                width: 40
                height: 40
                radius: 12
                anchors.verticalCenter: parent.verticalCenter
                x: root.expanded ? 4 : (parent.width - width) / 2
                color: Theme.soft(Theme.accent, 0.28)
                border.width: 1
                border.color: Theme.soft(Theme.accent, 0.55)
                Behavior on x {
                    NumberAnimation {
                        duration: Theme.normal
                        easing.type: Theme.easeOut
                    }
                }

                Text {
                    anchors.centerIn: parent
                    text: "V"
                    font.pixelSize: 20
                    font.weight: Font.Black
                    color: Theme.accent
                }
            }
            Text {
                anchors.left: mark.right
                anchors.leftMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                text: "VYTRIX"
                font.pixelSize: 16
                font.weight: Font.Bold
                font.letterSpacing: 2.6
                color: Theme.text
                opacity: root.expanded ? 1 : 0
                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.fast
                    }
                }
            }
        }

        Flickable {
            id: navFlick
            anchors.top: header.bottom
            anchors.topMargin: 10
            anchors.bottom: bottomColumn.top
            anchors.bottomMargin: 8
            width: parent.width
            clip: true
            contentWidth: width
            contentHeight: navColumn.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            interactive: true
            flickableDirection: Flickable.VerticalFlick
            Controls.ScrollBar.vertical: GlassScrollBar {}

            Column {
                id: navColumn
                width: parent.width
                spacing: 5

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
            spacing: 5

            Rectangle {
                width: parent.width
                height: 1
                color: Theme.divider
            }
            Item {
                width: 1
                height: 6
            }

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
