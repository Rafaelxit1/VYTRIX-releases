import QtQuick
import QtQuick.Effects
import QtQuick.Window
import Vytrix.UI

// Faixa de atualização (referência aprovada): um painel de vidro escuro, compacto e discreto,
// sem logótipo, botões nem controlos de janela. Durante a atualização bloqueia o resto da
// interface; arrastar a faixa move a janela.
Item {
    id: root

    property Window window
    // Visível enquanto descarrega/verifica/instala, ou a mostrar um erro recuperável.
    readonly property bool active: updateManager.blocking || updateManager.hasError
    readonly property bool failed: updateManager.hasError

    visible: opacity > 0.01
    opacity: active ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Theme.normal; easing.type: Theme.easeOut } }

    // Absorve todo o input por baixo (rato, toque e roda).
    MouseArea {
        anchors.fill: parent
        enabled: root.visible
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: (w) => w.accepted = true
    }
    // Teclado: nada passa para os controlos escondidos.
    focus: root.active
    Keys.onPressed: (e) => e.accepted = true

    Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.42) }

    // Erro recuperável: fecha sozinho e o botão Update volta a aparecer para repetir.
    Timer {
        interval: 7000
        running: root.failed && root.visible
        onTriggered: updateManager.dismissError()
    }

    Item {
        id: strip
        anchors.centerIn: parent
        width: Math.min(560, parent.width - 64)
        height: col.implicitHeight + 44
        scale: root.active ? 1 : 0.97
        Behavior on scale { NumberAnimation { duration: Theme.normal; easing.type: Theme.easeOut } }

        // Sombra suave
        Rectangle {
            id: shadowSource
            anchors.fill: parent
            radius: 22
            color: "black"
            visible: false
        }
        MultiEffect {
            anchors.fill: shadowSource
            source: shadowSource
            shadowEnabled: true
            shadowColor: Qt.rgba(0, 0, 0, 0.55)
            shadowBlur: 1.0
            shadowVerticalOffset: 10
            autoPaddingEnabled: true
        }

        Rectangle {
            id: panel
            anchors.fill: parent
            radius: 22
            color: "#1b1d25"
            opacity: 0.96
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.13)

            // Reflexo muito subtil no topo
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.075) }
                    GradientStop { position: 0.45; color: Qt.rgba(1, 1, 1, 0.0) }
                    GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0.02) }
                }
            }
        }

        Column {
            id: col
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 26
            anchors.rightMargin: 26
            spacing: 6

            Text {
                width: parent.width
                text: root.failed ? "A atualização não foi instalada" : "A instalar atualização"
                color: "#f4f6fb"
                font.pixelSize: 22
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                text: root.failed ? updateManager.errorText : "O VYTRIX irá reiniciar após a instalação."
                color: Qt.rgba(1, 1, 1, 0.62)
                font.pixelSize: 14
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }

            Item { width: 1; height: 6 }

            // Barra fina: progresso real (bytes recebidos / bytes totais) ou indeterminada.
            Rectangle {
                id: track
                width: parent.width
                height: 6
                radius: 3
                color: Qt.rgba(1, 1, 1, 0.10)
                clip: true
                visible: !root.failed

                readonly property bool indeterminate: updateManager.progress < 0

                Rectangle {
                    id: fill
                    visible: !track.indeterminate
                    height: parent.height
                    radius: 3
                    width: parent.width * Math.max(0, Math.min(1, updateManager.progress))
                    color: "#c9cbe0"
                    Behavior on width { NumberAnimation { duration: 120 } }
                }
                Rectangle {
                    id: sweep
                    visible: track.indeterminate
                    height: parent.height
                    width: parent.width * 0.28
                    radius: 3
                    color: "#c9cbe0"
                    opacity: 0.85
                    SequentialAnimation on x {
                        running: track.indeterminate && root.visible
                        loops: Animation.Infinite
                        NumberAnimation { from: -sweep.width; to: track.width; duration: 1300; easing.type: Easing.InOutQuad }
                    }
                }
            }

            Text {
                width: parent.width
                visible: !root.failed
                text: updateManager.progressText.length > 0 ? updateManager.progressText : updateManager.statusText
                color: Qt.rgba(1, 1, 1, 0.5)
                font.pixelSize: 13
                elide: Text.ElideRight
            }
        }

        // Arrastar a faixa move a janela.
        DragHandler {
            target: null
            onActiveChanged: if (active && root.window) root.window.startSystemMove()
        }
        HoverHandler { cursorShape: Qt.SizeAllCursor }

        Accessible.role: Accessible.StaticText
        Accessible.name: "Atualização do VYTRIX. " + (root.failed ? updateManager.errorText : updateManager.statusText)
    }
}
