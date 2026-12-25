import QtQuick
import Vytrix.UI

// Etiqueta de risco: Seguro (verde), Médio (laranja), Expert (vermelho).
Rectangle {
    id: root

    property string risk: "safe"      // "safe" | "medium" | "expert"
    property string customText: ""    // opcional: texto próprio (ex.: "Reinicia")
    property color customColor: "transparent"

    readonly property color tone: customColor.a > 0 ? customColor
                                : risk === "expert" ? Theme.danger
                                : risk === "medium" ? Theme.warning : Theme.success
    readonly property string label: customText !== "" ? customText
                                  : risk === "expert" ? "Expert"
                                  : risk === "medium" ? "Médio" : "Seguro"

    implicitWidth: row.implicitWidth + 18
    implicitHeight: 22
    radius: 11
    color: Theme.soft(tone)
    border.width: 1
    border.color: Theme.soft(tone, 0.5)

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6
        Rectangle {
            width: 6; height: 6; radius: 3
            anchors.verticalCenter: parent.verticalCenter
            color: root.tone
        }
        Text {
            text: root.label
            font.pixelSize: Theme.fsCaption
            font.weight: Font.DemiBold
            color: root.tone
        }
    }
}
