import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

PageBase {
    id: root

    title: "Rede"
    subtitle: "Diagnóstico de latência, adaptadores e parâmetros TCP do Windows"

    property string section: "monitor"
    property string monitorTarget: "1.1.1.1"
    readonly property var sectionOptions: [
        {
            v: "monitor",
            t: "Monitor"
        },
        {
            v: "adapters",
            t: "Adaptadores"
        },
        {
            v: "tcp",
            t: "TCP global"
        }
    ]

    Component.onCompleted: networkManager.refresh()
    onVisibleChanged: if (visible)
        networkManager.refresh()

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Segmented {
                options: root.sectionOptions
                current: root.section
                onPicked: value => root.section = value
            }

            Item {
                Layout.fillWidth: true
            }

            Text {
                text: networkManager.status
                color: Theme.textDim
                font.pixelSize: 11
                elide: Text.ElideRight
                Layout.maximumWidth: 340
            }

            GlassButton {
                text: "Atualizar"
                onClicked: networkManager.refresh()
            }
        }

        Banner {
            Layout.fillWidth: true
            visible: !networkManager.isAdmin
            kind: "warning"
            title: "Alterações de rede precisam de administrador"
            text: "A análise não altera a ligação. Para DNS, TCP ou registo por adaptador, reinicia o VYTRIX como administrador."
            GlassButton {
                text: "Reiniciar como administrador"
                primary: true
                onClicked: core.restartAsAdmin()
            }
        }

        GlassCard {
            visible: false
            Layout.fillWidth: true
            Layout.preferredHeight: networkManager.isAdmin ? 58 : 86
            hoverable: false
            RowLayout {
                anchors.fill: parent
                spacing: 12
                Text {
                    text: networkManager.isAdmin ? "✓" : "!"
                    color: networkManager.isAdmin ? Theme.success : Theme.warning
                    font.pixelSize: 21
                    font.weight: Font.Bold
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: networkManager.isAdmin ? "Permissões administrativas disponíveis" : "Diagnóstico disponível; alterações de rede requerem UAC"
                        color: Theme.text
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        visible: !networkManager.isAdmin
                        text: "A análise não altera a ligação. Para DNS, TCP ou registo por adaptador, reinicia o VYTRIX como administrador."
                        color: Theme.textDim
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                }
                GlassButton {
                    visible: !networkManager.isAdmin
                    text: "Reiniciar como administrador"
                    primary: true
                    onClicked: core.restartAsAdmin()
                }
            }
        }

        GlassCard {
            visible: !networkManager.stateReady
            Layout.fillWidth: true
            Layout.preferredHeight: 76
            hoverable: false
            ColumnLayout {
                anchors.fill: parent
                spacing: 4
                Text {
                    text: "Estado local de rede indisponível — alterações bloqueadas"
                    color: Theme.warning
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }
                Text {
                    text: networkManager.stateError
                    Layout.fillWidth: true
                    color: Theme.textDim
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.section === "monitor" ? 0 : root.section === "adapters" ? 1 : 2

            // MONITOR DE REDE
            Flickable {
                clip: true
                contentWidth: width
                contentHeight: monitorColumn.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                interactive: true
                flickableDirection: Flickable.VerticalFlick
                Controls.ScrollBar.vertical: GlassScrollBar {}

                ColumnLayout {
                    id: monitorColumn
                    width: parent.width
                    spacing: 12

                    GlassCard {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 108
                        hoverable: false
                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 6
                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: "Prioridade de tráfego do jogo"
                                    color: Theme.text
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                                Item {
                                    Layout.fillWidth: true
                                }
                                GlassButton {
                                    text: networkManager.gameTrafficPriority ? "Repor" : "Ativar"
                                    primary: !networkManager.gameTrafficPriority
                                    enabled: networkManager.isAdmin && networkManager.stateReady
                                    onClicked: networkManager.setGameTrafficPriority(!networkManager.gameTrafficPriority)
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                color: Theme.textDim
                                font.pixelSize: 11
                                text: networkManager.gameTrafficStatus + " Políticas QoS reversíveis para o Fortnite e jogos ativos. Netflix e browsers não são marcados."
                            }
                        }
                    }

                    GlassCard {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 142
                        hoverable: false
                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 10
                            Text {
                                text: "Monitor de ping"
                                color: Theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 38
                                    radius: 10
                                    color: Theme.chip
                                    border.width: 1
                                    border.color: Theme.glassBorder
                                    TextInput {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        verticalAlignment: TextInput.AlignVCenter
                                        text: root.monitorTarget
                                        color: Theme.text
                                        selectedTextColor: Theme.text
                                        selectionColor: Theme.accent
                                        font.pixelSize: 12
                                        onTextChanged: root.monitorTarget = text
                                        onAccepted: if (!networkManager.monitoring)
                                            networkManager.startMonitor(root.monitorTarget)
                                    }
                                }
                                GlassButton {
                                    text: networkManager.monitoring ? "Parar" : "Iniciar monitor"
                                    primary: !networkManager.monitoring
                                    danger: networkManager.monitoring
                                    onClicked: networkManager.monitoring ? networkManager.stopMonitor() : networkManager.startMonitor(root.monitorTarget)
                                }
                            }
                            Text {
                                text: "Amostras ICMP IPv4 a cada segundo. O destino pode ser um IP ou nome de domínio. ICMP pode ser filtrado por routers ou firewalls."
                                color: Theme.textDim
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        StatCard {
                            Layout.fillWidth: true
                            title: "Ping médio"
                            value: networkManager.pingHistory.length > 0 && networkManager.packetLoss < 100 ? networkManager.pingAverage.toFixed(1) + " ms" : "—"
                            hint: "Média das respostas recebidas"
                            tone: Theme.accent
                        }
                        StatCard {
                            Layout.fillWidth: true
                            title: "Jitter"
                            value: networkManager.pingHistory.length > 1 ? networkManager.pingJitter.toFixed(1) + " ms" : "—"
                            hint: "Variação média entre respostas consecutivas"
                            tone: Theme.accent
                        }
                        StatCard {
                            Layout.fillWidth: true
                            title: "Perda de pacotes"
                            value: networkManager.pingHistory.length > 0 ? networkManager.packetLoss.toFixed(1) + "%" : "—"
                            hint: "Últimas 60 amostras"
                            tone: networkManager.packetLoss > 2 ? Theme.warning : Theme.success
                        }
                    }

                    GlassCard {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 132
                        hoverable: false
                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 8
                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: "Histórico de latência"
                                    color: Theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                }
                                Item {
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: networkManager.pingHistory.length + " / 60 amostras"
                                    color: Theme.textDim
                                    font.pixelSize: 11
                                }
                            }
                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                Row {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    height: 66
                                    spacing: 3
                                    Repeater {
                                        model: networkManager.pingHistory
                                        delegate: Rectangle {
                                            required property var modelData
                                            width: Math.max(3, (parent.width - (networkManager.pingHistory.length - 1) * 3) / Math.max(1, networkManager.pingHistory.length))
                                            height: modelData.success ? Math.max(6, Math.min(60, 60 - Math.min(54, modelData.latency * 0.6))) : 5
                                            anchors.bottom: parent.bottom
                                            radius: 3
                                            color: modelData.success ? (modelData.latency >= 100 ? Theme.warning : Theme.accent) : Theme.danger
                                            opacity: modelData.success ? 0.9 : 0.65
                                        }
                                    }
                                }
                            }
                            Text {
                                text: networkManager.monitoring ? "Monitorização em curso" : "Inicia o monitor para recolher medições."
                                color: Theme.textDim
                                font.pixelSize: 11
                            }
                        }
                    }

                    GlassCard {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 72
                        hoverable: false
                        Text {
                            anchors.fill: parent
                            text: "Nota: o ping até 1.1.1.1 mede o percurso até esse servidor, não o ping dentro de um jogo. A rota, o servidor do jogo, o Wi-Fi e a carga da rede podem produzir valores diferentes."
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }

            // ADAPTADORES
            Flickable {
                clip: true
                contentWidth: width
                contentHeight: adaptersColumn.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                interactive: true
                flickableDirection: Flickable.VerticalFlick
                Controls.ScrollBar.vertical: GlassScrollBar {}

                ColumnLayout {
                    id: adaptersColumn
                    width: parent.width
                    spacing: 12

                    Repeater {
                        model: networkManager.adapters
                        delegate: GlassCard {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredHeight: 252 + (modelData.advancedProperties.length > 0 ? 24 : 0)
                            hoverable: true

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 8
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.name
                                        color: Theme.text
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                    }
                                    RiskChip {
                                        risk: modelData.up ? "safe" : "medium"
                                        customText: modelData.status
                                    }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.description + "  ·  " + modelData.type
                                    color: Theme.textDim
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                }
                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: 2
                                    columnSpacing: 18
                                    rowSpacing: 5
                                    Text {
                                        text: "Velocidade"
                                        color: Theme.textDim
                                        font.pixelSize: 11
                                    }
                                    Text {
                                        text: modelData.speedMbps > 0 ? modelData.speedMbps + " Mbps" : "—"
                                        color: Theme.text
                                        font.pixelSize: 11
                                    }
                                    Text {
                                        text: "IPv4"
                                        color: Theme.textDim
                                        font.pixelSize: 11
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.ipv4 || "—"
                                        color: Theme.text
                                        font.pixelSize: 11
                                        wrapMode: Text.WrapAnywhere
                                    }
                                    Text {
                                        text: "Gateway"
                                        color: Theme.textDim
                                        font.pixelSize: 11
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.gateway || "—"
                                        color: Theme.text
                                        font.pixelSize: 11
                                        wrapMode: Text.WrapAnywhere
                                    }
                                    Text {
                                        text: "DNS"
                                        color: Theme.textDim
                                        font.pixelSize: 11
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.dns || "—"
                                        color: Theme.text
                                        font.pixelSize: 11
                                        wrapMode: Text.WrapAnywhere
                                    }
                                    Text {
                                        text: "MAC"
                                        color: Theme.textDim
                                        font.pixelSize: 11
                                    }
                                    Text {
                                        text: modelData.mac || "—"
                                        color: Theme.text
                                        font.pixelSize: 11
                                    }
                                }
                                Rectangle {
                                    Layout.fillWidth: true
                                    height: 1
                                    color: Theme.glassBorder
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.nagleOptimized ? "Nagle/ACK: valores de baixa latência detetados" : "Nagle/ACK: configuração não confirmada"
                                        color: modelData.nagleChanged ? Theme.warning : Theme.textDim
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                    }
                                    GlassButton {
                                        text: modelData.nagleChanged ? "Restaurar" : "Configurar Nagle/ACK"
                                        danger: modelData.nagleChanged
                                        enabled: networkManager.isAdmin && networkManager.stateReady && modelData.up && (modelData.nagleChanged || !modelData.nagleOptimized)
                                        onClicked: modelData.nagleChanged ? networkManager.restoreAdapterSettings(modelData.id) : networkManager.setNagleOptimization(modelData.id, true)
                                    }
                                }
                                Text {
                                    visible: modelData.advancedProperties.length > 0
                                    Layout.fillWidth: true
                                    text: "Opções avançadas detetadas no driver: " + modelData.advancedProperties.join(", ") + ". A alteração destas opções depende do fabricante e fica em modo de leitura nesta fase."
                                    color: Theme.textDim
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                }
                                Text {
                                    visible: modelData.up && modelData.supportsDns
                                    Layout.fillWidth: true
                                    text: "As definições DNS deste adaptador podem ser geridas na página DNS."
                                    color: Theme.textDim
                                    font.pixelSize: 11
                                }
                            }
                        }
                    }

                    GlassCard {
                        visible: networkManager.adapters.length === 0
                        Layout.fillWidth: true
                        Layout.preferredHeight: 90
                        Text {
                            anchors.fill: parent
                            text: "Não foram encontrados adaptadores de rede. Verifica o estado do Windows e atualiza a página."
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }

            // TCP GLOBAL
            Flickable {
                clip: true
                contentWidth: width
                contentHeight: tcpColumn.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                interactive: true
                flickableDirection: Flickable.VerticalFlick
                Controls.ScrollBar.vertical: GlassScrollBar {}

                ColumnLayout {
                    id: tcpColumn
                    width: parent.width
                    spacing: 12

                    GlassCard {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 110
                        hoverable: false
                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 6
                            Text {
                                text: "Autotuning TCP"
                                color: Theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Text {
                                Layout.fillWidth: true
                                text: "O Windows ajusta automaticamente a janela TCP. O VYTRIX só disponibiliza o valor Normal (recomendado como ponto de partida), guarda o valor original e não aplica coleções aleatórias de parâmetros."
                                color: Theme.textDim
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                            }
                        }
                    }

                    Repeater {
                        model: networkManager.tcpSettings
                        delegate: GlassCard {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredHeight: 116
                            hoverable: true
                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 7
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.name
                                        color: Theme.text
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                    }
                                    RiskChip {
                                        risk: "safe"
                                        customText: modelData.effectiveSource
                                    }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "Autotuning: " + (modelData.autotuning === 0 ? "Desativado" : modelData.autotuning === 1 ? "Altamente restrito" : modelData.autotuning === 2 ? "Restrito" : modelData.autotuning === 3 ? "Normal" : modelData.autotuning === 4 ? "Experimental" : "Desconhecido") + "   ·   ECN: " + (modelData.ecn === 1 ? "Ativo" : modelData.ecn === 0 ? "Inativo" : "—")
                                    color: Theme.textDim
                                    font.pixelSize: 11
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    GlassButton {
                                        text: "Definir Normal"
                                        primary: true
                                        enabled: networkManager.isAdmin && networkManager.stateReady && modelData.managed && modelData.autotuning !== 3 && modelData.effectiveSource === "Local"
                                        onClicked: networkManager.setTcpAutotuningNormal(modelData.name)
                                    }
                                    GlassButton {
                                        text: "Restaurar original"
                                        danger: true
                                        visible: modelData.changed
                                        enabled: networkManager.isAdmin && networkManager.stateReady
                                        onClicked: networkManager.restoreTcpSettings(modelData.name)
                                    }
                                }
                            }
                        }
                    }

                    GlassCard {
                        visible: networkManager.tcpSettings.length === 0
                        Layout.fillWidth: true
                        Layout.preferredHeight: 90
                        Text {
                            anchors.fill: parent
                            text: "O provider WMI NetTCPIP não devolveu perfis TCP. A página continua disponível para diagnóstico de adaptadores; confirma os componentes de rede do Windows."
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }
        }
    }
}
