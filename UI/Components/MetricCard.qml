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
    implicitHeight: 156
    padding: 16
    hoverable: true

    Column {
        anchors.fill: parent
        spacing: 8

        Row {
            width: parent.width
            spacing: 8

            Rectangle {
                width: 32
                height: 32
                radius: 10
                color: Qt.rgba(root.tone.r, root.tone.g, root.tone.b, 0.16)
                border.width: 1
                border.color: Qt.rgba(root.tone.r, root.tone.g, root.tone.b, 0.28)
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
                width: parent.width - 44
                anchors.verticalCenter: parent.verticalCenter
                text: root.title
                font.pixelSize: Theme.fsCaption + 1
                font.weight: Font.DemiBold
                font.letterSpacing: 0.3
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
                font.pixelSize: Theme.fsMetric
                font.weight: Font.DemiBold
                color: root.available ? Theme.text : Theme.textDim
            }
            Text {
                text: root.available ? root.unit : ""
                anchors.baseline: metricValue.baseline
                font.pixelSize: Theme.fsCaption + 1
                color: Theme.textDim
            }
        }

        Item {
            width: parent.width
            height: 32
            Sparkline {
                anchors.fill: parent
                samples: root.samples
                sampleKey: root.sampleKey
                lineColor: root.tone
                opacity: root.available ? 0.95 : 0.18
            }
        }

        Text {
            width: parent.width
            text: root.hint
            font.pixelSize: Theme.fsCaption
            color: Theme.textFaint
            elide: Text.ElideRight
        }
    }
}
