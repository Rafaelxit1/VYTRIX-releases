import QtQuick
import Vytrix.UI

// Linha de definição: nome + descrição à esquerda, controlo à direita.
// A altura cresce com o texto (descrições longas já não invadem a linha seguinte).
Item {
    id: root

    property string label: ""
    property string hint: ""
    default property alias control: slot.data

    readonly property real textHeight: texts.implicitHeight
    implicitHeight: Math.max(Theme.rowHeight, textHeight + 2 * Theme.sp3)
    height: implicitHeight

    Column {
        id: texts
        anchors.left: parent.left
        anchors.right: slot.left
        anchors.rightMargin: Theme.sp4
        anchors.verticalCenter: parent.verticalCenter
        spacing: 3

        Text {
            width: parent.width
            text: root.label
            font.pixelSize: Theme.fsLabel
            font.weight: Font.Medium
            color: Theme.text
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            text: root.hint
            visible: text !== ""
            font.pixelSize: Theme.fsCaption + 1
            lineHeight: 1.15
            color: Theme.textDim
            wrapMode: Text.WordWrap
        }
    }

    Item {
        id: slot
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: childrenRect.width
        height: childrenRect.height
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.divider
    }
}
