import QtQuick
import Vytrix.UI

// Caixa de texto de vidro (uma linha).
Rectangle {
    id: root

    property alias text: field.text
    property string placeholder: ""
    property int maxLength: 253
    property var validator: null
    signal accepted()
    signal edited()

    implicitHeight: Theme.controlHeight + 2
    implicitWidth: 220
    radius: Theme.radiusSm + 2
    color: Theme.chip
    border.width: field.activeFocus ? 2 : 1
    border.color: field.activeFocus ? Theme.accent : (hover.hovered ? Theme.glassBorderHot : Theme.glassBorder)
    opacity: enabled ? 1 : Theme.disabledOpacity
    HoverHandler { id: hover }
    Behavior on border.color { ColorAnimation { duration: Theme.fast } }

    TextInput {
        id: field
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        verticalAlignment: TextInput.AlignVCenter
        color: Theme.text
        selectedTextColor: Theme.text
        selectionColor: Theme.accent
        font.pixelSize: Theme.fsBody
        clip: true
        maximumLength: root.maxLength
        validator: root.validator
        onAccepted: root.accepted()
        onTextEdited: root.edited()
    }
    Text {
        anchors.fill: field
        verticalAlignment: Text.AlignVCenter
        visible: field.text.length === 0 && !field.activeFocus
        text: root.placeholder
        color: Theme.textDim
        opacity: 0.7
        font.pixelSize: Theme.fsBody
        elide: Text.ElideRight
        leftPadding: 12
    }
}
