import QtQuick
import Vytrix.UI

// Seletor de opções em "pílulas" de vidro (ex.: Completo / Reduzido / Nenhum).
Rectangle {
    id: root

    property var options: []          // [{ v: "valor", t: "Texto" }, ...]
    property string current: ""
    signal picked(string value)

    implicitHeight: Theme.controlHeight
    opacity: enabled ? 1 : Theme.disabledOpacity
    implicitWidth: row.implicitWidth + 8
    radius: height / 2
    color: Theme.chip
    border.width: 1
    border.color: Theme.glassBorder

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 2

        Repeater {
            model: root.options
            delegate: Rectangle {
                id: seg
                required property var modelData
                readonly property bool active: modelData.v === root.current

                width: Math.min(label.implicitWidth + 28, 188)
                height: root.height - 8
                radius: height / 2
                color: active ? Theme.soft(Theme.accent, 0.38) : (segHover.hovered ? Theme.hoverFill : "transparent")
                border.width: active ? 1 : 0
                border.color: Theme.soft(Theme.accent, 0.85)
                Behavior on color { ColorAnimation { duration: Theme.fast } }

                Accessible.role: Accessible.RadioButton
                Accessible.name: modelData.t
                Accessible.checked: active
                HoverHandler { id: segHover; cursorShape: Qt.PointingHandCursor }
                Text {
                    id: label
                    width: parent.width - 16
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    anchors.centerIn: parent
                    text: seg.modelData.t
                    font.pixelSize: Theme.fsBody - 1
                    font.weight: seg.active ? Font.DemiBold : Font.Medium
                    color: seg.active ? Theme.text : Theme.textDim
                }
                MouseArea {
                    anchors.fill: parent
                    preventStealing: false
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.picked(seg.modelData.v)
                }
            }
        }
    }
}
