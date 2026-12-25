import QtQuick
import Vytrix.UI

GlassCard {
    id: root

    property string title: ""
    property string value: ""
    property string hint: ""
    property color tone: Theme.accent

    width: 280
    height: 132

    Column {
        anchors.fill: parent
        spacing: 6

        Row {
            spacing: 8
            Rectangle {
                width: 8
                height: 8
                radius: 4
                color: root.tone
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                text: root.title
                font.pixelSize: Theme.fsBody
                font.weight: Font.DemiBold
                color: Theme.textDim
            }
        }

        Text {
            width: parent.width
            text: root.value
            font.pixelSize: 30
            font.weight: Font.DemiBold
            color: Theme.text
            elide: Text.ElideRight
        }

        Text {
            width: parent.width
            text: root.hint
            wrapMode: Text.WordWrap
            font.pixelSize: 12
            color: Theme.textDim
        }
    }
}
