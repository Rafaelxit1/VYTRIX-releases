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

    Rectangle { anchors.fill: parent; color: Theme.overlayScrim }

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
        height: col.implicitHeight + 48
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
            color: Theme.dark ? "#171922" : "#f4f6fb"
            opacity: 0.97
            border.width: 1
            border.color: Theme.glassBorderHot

            // Reflexo muito subtil no topo
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, Theme.dark ? 0.09 : 0.45) }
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
            spacing: 7

            Row {
                width: parent.width
                spacing: 10
                Rectangle {
                    width: 28
                    height: 28
                    radius: 9
                    color: Theme.soft(root.failed ? Theme.danger : Theme.accent, 0.22)
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        anchors.centerIn: parent
                        text: root.failed ? Theme.toneIcon("error") : "\uE896"
                        font.family: Theme.iconFont
                        font.pixelSize: 13
                        color: root.failed ? Theme.danger : Theme.accent
                    }
                }
                Text {
                    width: parent.width - 38
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.failed ? "A atualização não foi instalada" : "A instalar atualização"
                    color: Theme.text
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
            }
            Text {
                width: parent.width
                text: root.failed ? updateManager.errorText : "O VYTRIX irá reiniciar após a instalação."
                color: Theme.textDim
                font.pixelSize: Theme.fsLabel
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }

            Item { width: 1; height: 6 }

            // Barra fina: progresso real (bytes recebidos / bytes totais) ou indeterminada.
            Rectangle {
                id: track
                width: parent.width
                height: 7
                radius: 4
                color: Theme.chip
                clip: true
                visible: !root.failed

                readonly property bool indeterminate: updateManager.progress < 0

                Rectangle {
                    id: fill
                    visible: !track.indeterminate
                    height: parent.height
                    radius: 4
                    width: parent.width * Math.max(0, Math.min(1, updateManager.progress))
                    color: Theme.accent
                    Behavior on width { NumberAnimation { duration: 120 } }
                }
                Rectangle {
                    id: sweep
                    visible: track.indeterminate
                    height: parent.height
                    width: parent.width * 0.28
                    radius: 4
                    color: Theme.accent
                    opacity: 0.88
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
                color: Theme.textFaint
                font.pixelSize: Theme.fsBody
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
