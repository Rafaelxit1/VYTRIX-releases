import QtQuick
import QtQuick.Controls as Controls
import Vytrix.UI

// Ícone "?" que mostra uma explicação num balão escuro ao passar o rato.
Item {
    id: root

    property string text: ""
    implicitWidth: 18
    implicitHeight: 18

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: hover.hovered ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.35) : Theme.chip
        border.width: 1
        border.color: hover.hovered ? Theme.accent : Theme.glassBorder
        Behavior on color { ColorAnimation { duration: Theme.fast } }
        Text {
            anchors.centerIn: parent
            text: "?"
            font.pixelSize: 11
            font.weight: Font.Bold
            color: Theme.text
        }
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }

    Controls.ToolTip {
        visible: hover.hovered && root.text !== ""
        delay: 120
        timeout: 0
        x: root.width / 2 - 20
        y: root.height + 8
        contentItem: Text {
            text: root.text
            width: 270
            wrapMode: Text.WordWrap
            font.pixelSize: 11
            lineHeight: 1.15
            color: "#f3f6fc"
        }
        background: Rectangle {
            radius: 12
            color: "#161a26"
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.14)
        }
        padding: 12
    }
}
