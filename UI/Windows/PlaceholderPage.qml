import QtQuick
import Vytrix.UI

PageBase {
    id: root

    property int phase: 2
    property string blurb: ""

    GlassCard {
        width: Math.min(parent.width, 680)
        height: 150

        Column {
            anchors.fill: parent
            spacing: 10

            Rectangle {
                width: chipText.implicitWidth + 24
                height: 26
                radius: 13
                color: Qt.rgba(0.30, 0.64, 1, 0.18)
                border.width: 1
                border.color: Qt.rgba(0.30, 0.64, 1, 0.45)

                Text {
                    id: chipText
                    anchors.centerIn: parent
                    text: "Fase " + (root.phase < 10 ? "0" : "") + root.phase
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    color: Theme.accent
                }
            }

            Text {
                width: parent.width
                text: root.blurb
                wrapMode: Text.WordWrap
                font.pixelSize: 14
                color: Theme.text
            }
            Text {
                width: parent.width
                text: "Esta secção ainda não existe. Só avançamos depois de cada fase anterior estar a funcionar."
                wrapMode: Text.WordWrap
                font.pixelSize: 12
                color: Theme.textDim
            }
        }
    }
}
