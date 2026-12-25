import QtQuick
import Vytrix.UI

// Capa de jogo: imagem local quando existe, senão um fundo estável com a inicial.
Item {
    id: root

    property string title: ""
    property string coverUrl: ""
    property bool running: false
    property bool favorite: false
    property bool selected: false
    signal activated
    signal favoriteToggled

    function coverHue(name) {
        var h = 0;
        for (var i = 0; i < name.length; ++i)
            h = (h * 31 + name.charCodeAt(i)) % 360;
        return h / 360;
    }

    Rectangle {
        id: frame
        anchors.fill: parent
        radius: Theme.radiusMd
        clip: true
        border.width: root.selected ? 2 : 1
        border.color: root.selected ? Theme.accent : Theme.glassBorder
        color: Theme.bgElevated

        Image {
            id: coverImage
            anchors.fill: parent
            source: root.coverUrl
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            visible: root.coverUrl !== "" && status === Image.Ready
        }

        Rectangle {
            anchors.fill: parent
            visible: !coverImage.visible
            gradient: Gradient {
                GradientStop {
                    position: 0.0
                    color: Qt.hsla(root.coverHue(root.title), 0.42, Theme.dark ? 0.28 : 0.62, 1)
                }
                GradientStop {
                    position: 1.0
                    color: Qt.hsla((root.coverHue(root.title) + 0.08) % 1, 0.38, Theme.dark ? 0.14 : 0.46, 1)
                }
            }
            Text {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -root.height * 0.06
                text: root.title.length > 0 ? root.title.charAt(0).toUpperCase() : "?"
                font.pixelSize: Math.round(root.width * 0.38)
                font.weight: Font.DemiBold
                color: Qt.rgba(1, 1, 1, 0.88)
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: nameCol.implicitHeight + Theme.sp3 * 2
            color: Qt.rgba(0, 0, 0, 0.58)
            Column {
                id: nameCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: Theme.sp3
                anchors.rightMargin: Theme.sp3
                spacing: 1
                Text {
                    width: parent.width
                    text: root.title
                    color: "white"
                    font.pixelSize: Theme.fsBody
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Text {
                    width: parent.width
                    text: "Em execução"
                    visible: root.running
                    color: Theme.success
                    font.pixelSize: Theme.fsCaption
                }
            }
        }

        Rectangle {
            visible: root.running
            x: Theme.sp3
            y: Theme.sp3
            width: 10
            height: 10
            radius: 5
            color: Theme.success
            border.width: 2
            border.color: Qt.rgba(0, 0, 0, 0.4)
        }

        MouseArea {
            anchors.fill: parent
            preventStealing: false
            cursorShape: Qt.PointingHandCursor
            onClicked: root.activated()
        }

        Rectangle {
            id: fav
            z: 2
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: Theme.sp2
            width: 28
            height: 28
            radius: 14
            color: Qt.rgba(0, 0, 0, 0.45)
            Text {
                anchors.centerIn: parent
                text: root.favorite ? "★" : "☆"
                color: root.favorite ? Theme.warning : "white"
                font.pixelSize: 14
            }
            MouseArea {
                anchors.fill: parent
                preventStealing: false
                onClicked: root.favoriteToggled()
            }
        }
    }

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }
    Accessible.role: Accessible.Button
    Accessible.name: root.title
}
