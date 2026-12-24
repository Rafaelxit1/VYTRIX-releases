import QtQuick
import QtQuick.Layouts
import Vytrix.UI

// Cabeçalho de secção dentro de uma página: título + descrição + ações à direita.
RowLayout {
    id: root

    property string title: ""
    property string description: ""
    default property alias actions: actionRow.data

    spacing: Theme.sp4

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2
        Text {
            Layout.fillWidth: true
            text: root.title
            font.pixelSize: Theme.fsSection
            font.weight: Font.DemiBold
            color: Theme.text
            wrapMode: Text.WordWrap
        }
        Text {
            Layout.fillWidth: true
            visible: root.description !== ""
            text: root.description
            font.pixelSize: Theme.fsBody - 1
            color: Theme.textDim
            wrapMode: Text.WordWrap
        }
    }
    Row { id: actionRow; spacing: Theme.sp2; Layout.alignment: Qt.AlignVCenter }
}
