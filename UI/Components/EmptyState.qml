import QtQuick
import QtQuick.Layouts
import Vytrix.UI

// Estado vazio honesto: diz porque não há dados e o que fazer. Nunca mostra números inventados.
ColumnLayout {
    id: root

    property string icon: "\uE946"
    property string title: ""
    property string text: ""
    default property alias actions: actionRow.data

    spacing: Theme.sp2

    Rectangle {
        Layout.alignment: Qt.AlignHCenter
        width: 56; height: 56; radius: 18
        color: Theme.soft(Theme.accent, 0.14)
        border.width: 1
        border.color: Theme.soft(Theme.accent, 0.32)
        Text { anchors.centerIn: parent; text: root.icon; font.family: Theme.iconFont; font.pixelSize: 22; color: Theme.accent }
    }
    Text {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        text: root.title
        font.pixelSize: Theme.fsSection
        font.weight: Font.DemiBold
        color: Theme.text
        wrapMode: Text.WordWrap
    }
    Text {
        Layout.fillWidth: true
        Layout.maximumWidth: 420
        Layout.alignment: Qt.AlignHCenter
        horizontalAlignment: Text.AlignHCenter
        visible: text !== ""
        text: root.text
        font.pixelSize: Theme.fsBody
        lineHeight: 1.15
        color: Theme.textDim
        wrapMode: Text.WordWrap
    }
    Row { id: actionRow; Layout.alignment: Qt.AlignHCenter; spacing: Theme.sp2; Layout.topMargin: Theme.sp2 }
}
