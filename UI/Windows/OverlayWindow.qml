import QtQuick
import QtQuick.Window
import Vytrix.UI

// Janela independente, sempre no topo. Não injeta código nem faz hooks no processo do jogo.
Window {
    id: root

    width: 286
    height: 154
    x: 28
    y: 120
    visible: appSettings.gameOverlayEnabled
    color: "transparent"
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    title: "VYTRIX Overlay"
    transientParent: null

    Rectangle {
        anchors.fill: parent
        radius: 16
        color: Theme.dark ? "#e50c101b" : "#edf6f8ff"
        border.width: 1
        border.color: Theme.glassBorderHot

        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: 15
            gradient: Gradient {
                GradientStop { position: 0; color: Theme.glassSheen }
                GradientStop { position: 0.38; color: "transparent" }
            }
        }

        Column {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 9

            Row {
                width: parent.width
                spacing: 8
                Rectangle { width: 7; height: 7; radius: 4; color: Theme.success; anchors.verticalCenter: parent.verticalCenter }
                Text { text: "VYTRIX"; color: Theme.text; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1.1; anchors.verticalCenter: parent.verticalCenter }
                Item { width: 1; height: 1 }
                Text {
                    text: "×"
                    color: Theme.textDim
                    font.pixelSize: 16
                    anchors.verticalCenter: parent.verticalCenter
                    MouseArea { anchors.fill: parent; onClicked: appSettings.gameOverlayEnabled = false }
                }
            }

            Grid {
                width: parent.width
                columns: 2
                rowSpacing: 12
                columnSpacing: 12

                Column {
                    spacing: 2
                    Text { text: "CPU"; color: Theme.textDim; font.pixelSize: 11 }
                    Text { text: telemetry.cpuAvailable ? Math.round(telemetry.cpuUsage) + "%" : "—"; color: Theme.text; font.pixelSize: 19; font.weight: Font.DemiBold }
                }
                Column {
                    spacing: 2
                    Text { text: "GPU · motor 3D"; color: Theme.textDim; font.pixelSize: 11 }
                    Text { text: telemetry.gpuAvailable ? Math.round(telemetry.gpuUsage) + "%" : "N/D"; color: Theme.text; font.pixelSize: 19; font.weight: Font.DemiBold }
                }
                Column {
                    spacing: 2
                    Text { text: "RAM"; color: Theme.textDim; font.pixelSize: 11 }
                    Text { text: telemetry.ramAvailable ? telemetry.ramUsedGb.toFixed(1) + " / " + telemetry.ramTotalGb.toFixed(1) + " GB" : "—"; color: Theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                }
                Column {
                    spacing: 2
                    Text { text: "PING"; color: Theme.textDim; font.pixelSize: 11 }
                    Text { text: networkManager.monitoring ? Math.round(networkManager.pingAverage) + " ms" : "Inactivo"; color: Theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                }
            }

        }
    }

    // Arrastar pela barra superior para reposicionar o painel.
    MouseArea {
        x: 8; y: 4; width: parent.width - 72; height: 28
        cursorShape: Qt.SizeAllCursor
        onPressed: root.startSystemMove()
    }
}
