import QtQuick
import Vytrix.UI

GlassCard {
    id: root

    property string title: ""
    property string value: "—"
    property string unit: ""
    property string hint: ""
    property string icon: ""
    property color tone: Theme.accent
    property var samples: []
    property string sampleKey: "cpu"
    property bool available: true

    implicitWidth: 250
    implicitHeight: 150
    padding: 16
    hoverable: true

    Column {
        anchors.fill: parent
        spacing: 7

        Row {
            width: parent.width
            spacing: 8

            Rectangle {
                width: 30
                height: 30
                radius: 10
                color: Qt.rgba(root.tone.r, root.tone.g, root.tone.b, 0.15)
                anchors.verticalCenter: parent.verticalCenter
                Text {
                    anchors.centerIn: parent
                    text: root.icon
                    font.family: Theme.iconFont
                    font.pixelSize: 14
                    color: root.tone
                }
            }
            Text {
                width: parent.width - 42
                anchors.verticalCenter: parent.verticalCenter
                text: root.title
                font.pixelSize: 12
                font.weight: Font.DemiBold
                color: Theme.textDim
                elide: Text.ElideRight
            }
        }

        Row {
            width: parent.width
            spacing: 4
            Text {
                id: metricValue
                text: root.available ? root.value : "N/D"
                font.pixelSize: 28
                font.weight: Font.DemiBold
                color: root.available ? Theme.text : Theme.textDim
            }
            Text {
                text: root.available ? root.unit : ""
                anchors.baseline: metricValue.baseline
                font.pixelSize: 12
                color: Theme.textDim
            }
        }

        Item {
            width: parent.width
            height: 30
            Sparkline {
                anchors.fill: parent
                samples: root.samples
                sampleKey: root.sampleKey
                lineColor: root.tone
                opacity: root.available ? 0.92 : 0.18
            }
        }

        Text {
            width: parent.width
            text: root.hint
            font.pixelSize: 11
            color: Theme.textDim
            elide: Text.ElideRight
        }
    }
}
