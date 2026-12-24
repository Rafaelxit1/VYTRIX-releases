import QtQuick
import QtQuick.Layouts
import Vytrix.UI

// Estrutura comum a todas as páginas: título, subtítulo, ações opcionais no cabeçalho e entrada animada.
// Hierarquia: título da página (28) > subtítulo (13). Texto longo quebra linha; nunca é cortado.
Item {
    id: root

    property string title: ""
    property string subtitle: ""
    property string eyebrow: ""                 // opcional: pequena etiqueta por cima do título
    default property alias content: body.data
    property alias headerActions: headerRow.data

    onVisibleChanged: if (visible) enter.restart()

    Item {
        id: slide
        anchors.fill: parent
        transform: Translate { id: shift; y: 0 }

        RowLayout {
            id: header
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Theme.sp4

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Text {
                    visible: root.eyebrow !== ""
                    text: root.eyebrow.toUpperCase()
                    font.pixelSize: Theme.fsEyebrow
                    font.weight: Font.Bold
                    font.letterSpacing: 1.5
                    color: Theme.accent
                }
                Text {
                    Layout.fillWidth: true
                    text: root.title
                    font.pixelSize: Theme.fsTitle
                    font.weight: Font.DemiBold
                    color: Theme.text
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
                Text {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: root.subtitle
                    font.pixelSize: Theme.fsBody
                    lineHeight: 1.15
                    color: Theme.textDim
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
            }
            Row {
                id: headerRow
                spacing: Theme.sp2
                Layout.alignment: Qt.AlignTop | Qt.AlignRight
            }
        }

        Item {
            id: body
            anchors.top: header.bottom
            anchors.topMargin: Theme.sp6
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
        }
    }

    ParallelAnimation {
        id: enter
        NumberAnimation { target: slide; property: "opacity"; from: 0; to: 1; duration: Theme.normal; easing.type: Theme.easeOut }
        NumberAnimation { target: shift; property: "y"; from: 12; to: 0; duration: Theme.normal; easing.type: Theme.easeOut }
    }
}
