import QtQuick
import QtQuick.Layouts
import Vytrix.UI

// Aviso embutido na página (info / success / warning / error). Estado = ícone + título + cor,
// nunca só a cor. Texto com quebra de linha: nunca é cortado.
Item {
    id: root

    property string kind: "info"          // info | success | warning | error
    property string title: ""
    property string text: ""
    default property alias actions: actionRow.data

    readonly property color tone: Theme.tone(kind)
    implicitHeight: box.implicitHeight
    implicitWidth: 320
    visible: title !== "" || text !== ""

    Rectangle {
        id: box
        width: parent.width
        implicitHeight: Math.max(48, inner.implicitHeight + 2 * Theme.sp3)
        radius: Theme.radiusMd
        color: Theme.soft(root.tone)
        border.width: 1
        border.color: Theme.soft(root.tone, 0.45)

        RowLayout {
            id: inner
            anchors.fill: parent
            anchors.margins: Theme.sp3
            anchors.leftMargin: Theme.sp4
            spacing: Theme.sp3

            Text {
                Layout.alignment: Qt.AlignTop
                text: Theme.toneIcon(root.kind)
                font.family: Theme.iconFont
                font.pixelSize: Theme.fsSection
                color: root.tone
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    Layout.fillWidth: true
                    visible: root.title !== ""
                    text: root.title
                    font.pixelSize: Theme.fsBody
                    font.weight: Font.DemiBold
                    color: Theme.text
                    wrapMode: Text.WordWrap
                }
                Text {
                    Layout.fillWidth: true
                    visible: root.text !== ""
                    text: root.text
                    font.pixelSize: Theme.fsBody - 1
                    lineHeight: 1.15
                    color: Theme.textDim
                    wrapMode: Text.WordWrap
                }
            }
            Row { id: actionRow; spacing: Theme.sp2; Layout.alignment: Qt.AlignVCenter }
        }
    }
}
