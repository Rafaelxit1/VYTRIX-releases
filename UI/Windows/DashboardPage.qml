import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import Vytrix.UI

// Início: estado do PC em direto e atalhos para as secções principais.
PageBase {
    id: root

    title: "Início"
    subtitle: "O estado do teu PC agora"

    signal navigateRequested(int pageIndex)

    Controls.ScrollView {
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        Controls.ScrollBar.vertical: GlassScrollBar { }
        Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff

        ColumnLayout {
            id: content
            width: parent.width - 12
            spacing: Theme.gap

            GridLayout {
                Layout.fillWidth: true
                columns: width < 760 ? 2 : 4
                columnSpacing: Theme.gap
                rowSpacing: Theme.gap

                MetricCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 170
                    title: "Processador"
                    icon: "\uE950"
                    value: telemetry.cpuAvailable ? telemetry.cpuUsage.toFixed(0) : "—"
                    unit: "%"
                    available: telemetry.cpuAvailable
                    tone: Theme.accent
                    samples: telemetry.history
                    sampleKey: "cpu"
                    hint: "Utilização total"
                }
                MetricCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 170
                    title: "Placa gráfica"
                    icon: "\uE7F4"
                    value: telemetry.gpuAvailable ? telemetry.gpuUsage.toFixed(0) : "—"
                    unit: "%"
                    available: telemetry.gpuAvailable
                    tone: Theme.success
                    samples: telemetry.history
                    sampleKey: "gpu"
                    hint: telemetry.gpuAvailable ? telemetry.gpuLabel : "Indisponível neste driver"
                }
                MetricCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 170
                    title: "Memória"
                    icon: "\uE964"
                    value: telemetry.ramAvailable ? telemetry.ramUsage.toFixed(0) : "—"
                    unit: "%"
                    available: telemetry.ramAvailable
                    tone: Theme.info
                    samples: telemetry.history
                    sampleKey: "ram"
                    hint: telemetry.ramAvailable ? telemetry.ramUsedGb.toFixed(1) + " de " + telemetry.ramTotalGb.toFixed(1) + " GB" : "Indisponível"
                }
                MetricCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 170
                    title: "Latência"
                    icon: "\uE968"
                    value: networkManager.monitoring ? networkManager.pingAverage.toFixed(0) : "—"
                    unit: networkManager.monitoring ? "ms" : ""
                    available: networkManager.monitoring && networkManager.pingHistory.length > 0
                    tone: Theme.warning
                    samples: networkManager.pingHistory
                    sampleKey: "latency"
                    hint: networkManager.monitoring ? "Jitter " + networkManager.pingJitter.toFixed(1) + " ms · perda " + networkManager.packetLoss.toFixed(1) + " %" : "Inicia em Internet › Rede"
                }
            }

            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 88
                hoverable: false
                RowLayout {
                    anchors.fill: parent
                    spacing: Theme.sp4
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Text { text: "PAINEL DURANTE O JOGO"; color: Theme.textDim; font.pixelSize: Theme.fsEyebrow; font.weight: Font.Bold; font.letterSpacing: 0.6 }
                        Text { Layout.fillWidth: true; text: "Janela por cima do jogo com CPU, GPU, RAM e ping. Não injeta nada no jogo."; color: Theme.textDim; font.pixelSize: Theme.fsBody; wrapMode: Text.WordWrap }
                    }
                    GlassButton {
                        text: appSettings.gameOverlayEnabled ? "Desativar" : "Ativar"
                        primary: !appSettings.gameOverlayEnabled
                        onClicked: appSettings.gameOverlayEnabled = !appSettings.gameOverlayEnabled
                    }
                }
            }
        }
    }
}
