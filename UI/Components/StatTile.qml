import QtQuick
import QtQuick.Layouts
import Vytrix.UI

// Valor medido com unidade. Sem medição mostra "—" (nunca 0).
GlassCard {
    id: root

    property string title: ""
    property var value: -1          // número (< 0 ou undefined = sem medição)
    property string unit: ""
    property int decimals: 1
    property string hint: ""
    property string help: ""
    property color tone: Theme.text

    readonly property bool has: value !== undefined && value !== null && Number(value) >= 0

    implicitWidth: 150
    implicitHeight: 96
    padding: Theme.sp4-2
    hoverable: false

    ColumnLayout {
        anchors.fill: parent
        spacing: 2
        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: root.title
                font.pixelSize: Theme.fsCaption
                font.weight: Font.DemiBold
                font.letterSpacing: 0.3
                color: Theme.textDim
                elide: Text.ElideRight
            }
            HelpTip { visible: root.help !== ""; text: root.help }
        }
        Row {
            spacing: 4
            Text {
                text: root.has ? Number(root.value).toFixed(root.decimals) : "—"
                font.pixelSize: Theme.fsMetric
                font.weight: Font.DemiBold
                color: root.has ? root.tone : Theme.textDim
            }
            Text {
                visible: root.has
                anchors.baseline: undefined
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 5
                text: root.unit
                font.pixelSize: 12
                color: Theme.textDim
            }
        }
        Text {
            Layout.fillWidth: true
            text: root.hint
            font.pixelSize: 11
            color: Theme.textDim
            elide: Text.ElideRight
        }
    }
}
