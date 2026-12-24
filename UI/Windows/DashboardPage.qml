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
                    title: "Memória"
                    icon: "\uE950"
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

            GridLayout {
                Layout.fillWidth: true
                columns: width < 760 ? 1 : 3
                columnSpacing: Theme.gap
                rowSpacing: Theme.gap

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 164
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: Theme.sp2
                        Text { text: "Tweaks"; color: Theme.textDim; font.pixelSize: Theme.fsBody; font.weight: Font.DemiBold }
                        Row {
                            spacing: Theme.sp2
                            Text { id: nTweaks; text: String(tweaks.activeCount); color: Theme.text; font.pixelSize: Theme.fsMetric; font.weight: Font.DemiBold }
                            Text { anchors.baseline: nTweaks.baseline; text: tweaks.activeCount === 1 ? "ativo" : "ativos"; color: Theme.textDim; font.pixelSize: Theme.fsBody }
                        }
                        Text { Layout.fillWidth: true; text: tweaks.driftCount > 0 ? tweaks.driftCount + " alterado(s) por outro programa" : "Nenhuma alteração externa"; color: tweaks.driftCount > 0 ? Theme.warning : Theme.textDim; font.pixelSize: Theme.fsCaption + 1; elide: Text.ElideRight }
                        Item { Layout.fillHeight: true }
                        GlassButton { text: "Abrir tweaks"; primary: true; onClicked: root.navigateRequested(20) }
                    }
                }
                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 164
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: Theme.sp2
                        Text { text: "Jogos"; color: Theme.textDim; font.pixelSize: Theme.fsBody; font.weight: Font.DemiBold }
                        Row {
                            spacing: Theme.sp2
                            Text { id: nGames; text: String(gameAgent.runningCount); color: Theme.text; font.pixelSize: Theme.fsMetric; font.weight: Font.DemiBold }
                            Text { anchors.baseline: nGames.baseline; text: gameAgent.runningCount === 1 ? "em execução" : "em execução"; color: Theme.textDim; font.pixelSize: Theme.fsBody }
                        }
                        Text { Layout.fillWidth: true; text: gameAgent.games.length + " na biblioteca"; color: Theme.textDim; font.pixelSize: Theme.fsCaption + 1 }
                        Item { Layout.fillHeight: true }
                        GlassButton { text: "Abrir biblioteca"; onClicked: root.navigateRequested(30) }
                    }
                }
                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 164
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: Theme.sp2
                        Text { text: "Painel durante o jogo"; color: Theme.textDim; font.pixelSize: Theme.fsBody; font.weight: Font.DemiBold }
                        Text { Layout.fillWidth: true; text: "Janela por cima do jogo com CPU, GPU, RAM e ping. Não injeta nada no jogo."; color: Theme.textDim; font.pixelSize: Theme.fsCaption + 1; wrapMode: Text.WordWrap }
                        Item { Layout.fillHeight: true }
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
}
