import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

PageBase {
    id: root

    title: "Sistema"
    subtitle: "Serviços, tarefas agendadas e energia"

    property string section: "services"
    property bool confirmGamePlan: false
    readonly property var sectionOptions: [
        { v: "services", t: "Serviços" },
        { v: "tasks", t: "Tarefas" },
        { v: "power", t: "Energia" }
    ]

    Component.onCompleted: systemOperations.refresh()

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Segmented {
                options: root.sectionOptions
                current: root.section
                onPicked: (value) => root.section = value
            }

            Item { Layout.fillWidth: true }

            GlassButton {
                text: "Atualizar"
                onClicked: systemOperations.refresh()
            }
        }

        GlassCard {
            Layout.fillWidth: true
            Layout.preferredHeight: serviceClient.connected ? 178 : 196
            hoverable: false
            ColumnLayout {
                anchors.fill: parent
                spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: serviceClient.connected ? "✓" : "!"
                        color: serviceClient.connected ? Theme.success : Theme.warning
                        font.pixelSize: 20
                        font.weight: Font.Bold
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            text: "Serviço VYTRIX"
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Text {
                            Layout.fillWidth: true
                            text: serviceClient.statusText
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                        }
                    }
                    GlassButton { text: "Atualizar"; onClicked: serviceClient.refresh() }
                }
                RowLayout {
                    Layout.fillWidth: true
                    GlassButton {
                        text: serviceClient.installed ? "Reparar / iniciar serviço" : "Instalar serviço"
                        primary: true
                        visible: !serviceClient.connected && serviceClient.installAvailable
                        onClicked: serviceClient.installService()
                    }
                    GlassButton {
                        text: "Remover serviço"
                        danger: true
                        visible: serviceClient.installed
                        onClicked: serviceClient.uninstallService()
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    GlassButton {
                        text: "Criar ponto de restauro"
                        enabled: serviceClient.connected
                        onClicked: serviceClient.createRestorePoint()
                    }
                    GlassButton {
                        text: "Restaurar alterações"
                        danger: true
                        visible: serviceClient.snapshotCount > 0
                        enabled: serviceClient.connected
                        onClicked: systemOperations.restoreAllManagedChanges()
                    }
                }
                Text {
                    visible: serviceClient.connected
                    text: "Watchdog: " + (serviceClient.recoveryPending ? "arranque por validar" : "sem recuperação pendente")
                          + " · falhas consecutivas: " + serviceClient.failedBoots
                          + " · snapshots protegidos: " + serviceClient.snapshotCount
                    color: Theme.textDim
                    font.pixelSize: 11
                }
            }
        }

        GlassCard {
            visible: !systemOperations.isAdmin
            Layout.fillWidth: true
            Layout.preferredHeight: (systemOperations.isAdmin || systemOperations.privilegedOperationsAvailable) ? 62 : 92
            hoverable: false
            RowLayout {
                anchors.fill: parent
                spacing: 12
                Text {
                    text: systemOperations.isAdmin ? "✓" : "!"
                    color: systemOperations.isAdmin ? Theme.success : Theme.warning
                    font.pixelSize: 22
                    font.weight: Font.Bold
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Text {
                        text: systemOperations.isAdmin ? "Sessão com permissões de administrador" : (systemOperations.privilegedOperationsAvailable ? "Serviço privilegiado disponível" : "Algumas operações precisam de permissões de administrador")
                        color: Theme.text
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Text {
                        visible: !systemOperations.isAdmin
                        text: systemOperations.privilegedOperationsAvailable
                            ? "O serviço privilegiado gere as alterações autorizadas de serviços e tarefas sem UAC por operação."
                            : "Instala o Serviço VYTRIX para gerir serviços e tarefas autorizados sem pedir UAC em cada alteração."
                        color: Theme.textDim
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                }
                GlassButton {
                    visible: !systemOperations.isAdmin && !systemOperations.privilegedOperationsAvailable
                    text: "Reiniciar como administrador"
                    primary: true
                    onClicked: core.restartAsAdmin()
                }
            }
        }

        GlassCard {
            visible: !systemOperations.stateReady
            Layout.fillWidth: true
            Layout.preferredHeight: 96
            hoverable: false
            ColumnLayout {
                anchors.fill: parent
                spacing: 5
                Text {
                    text: "Estado local indisponível — alterações bloqueadas"
                    color: Theme.warning
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }
                Text {
                    Layout.fillWidth: true
                    text: systemOperations.stateError
                    color: Theme.textDim
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.section === "services" ? 0 : root.section === "tasks" ? 1 : 2

            // SERVIÇOS
            ServicesPanel { }

            // TAREFAS AGENDADAS
            Flickable {
                clip: true
                contentWidth: width
                contentHeight: tasksColumn.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                interactive: true
                flickableDirection: Flickable.VerticalFlick
                Controls.ScrollBar.vertical: GlassScrollBar { }

                ColumnLayout {
                    id: tasksColumn
                    width: parent.width
                    spacing: 12

                    Repeater {
                        model: systemOperations.scheduledTasks
                        delegate: GlassCard {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredHeight: 190
                            hoverable: true

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 8
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.title
                                        color: Theme.text
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                        wrapMode: Text.WordWrap
                                    }
                                    RiskChip { risk: modelData.risk }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.description
                                    color: Theme.textDim
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.present ? (modelData.enabled ? "Estado: Ativa" : "Estado: Desativada")
                                                           : (modelData.error !== "" ? "Indisponível: " + modelData.error : "Não instalada nesta versão do Windows.")
                                    color: modelData.changed ? Theme.warning : Theme.text
                                    font.pixelSize: 11
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    GlassButton {
                                        text: "Desativar tarefa"
                                        danger: true
                                        enabled: systemOperations.stateReady && systemOperations.privilegedOperationsAvailable && modelData.present && modelData.enabled && !modelData.changed
                                        onClicked: systemOperations.disableScheduledTask(modelData.id)
                                    }
                                    GlassButton {
                                        text: "Restaurar original"
                                        visible: modelData.changed
                                        enabled: systemOperations.stateReady && systemOperations.privilegedOperationsAvailable
                                        onClicked: systemOperations.restoreScheduledTask(modelData.id)
                                    }
                                    Text {
                                        visible: modelData.present && !modelData.enabled && !modelData.changed
                                        text: "Já estava desativada; o VYTRIX não a altera."
                                        color: Theme.textDim
                                        font.pixelSize: 11
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // ENERGIA
            Flickable {
                clip: true
                contentWidth: width
                contentHeight: powerColumn.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                interactive: true
                flickableDirection: Flickable.VerticalFlick
                Controls.ScrollBar.vertical: GlassScrollBar { }

                ColumnLayout {
                    id: powerColumn
                    width: parent.width
                    spacing: Theme.gap

                    GlassCard {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 250
                        hoverable: false

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 12
                            Text {
                                text: "Plano de energia ativo"
                                color: Theme.textDim
                                font.pixelSize: 12
                            }
                            Text {
                                text: systemOperations.activePowerPlan
                                color: Theme.text
                                font.pixelSize: 22
                                font.weight: Font.DemiBold
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Text {
                                Layout.fillWidth: true
                                text: "O VYTRIX cria uma cópia do plano atual com o nome VYTRIX Jogo. Não modifica o plano original. As alterações são apenas para alimentação AC; os valores em bateria não são escritos."
                                color: Theme.textDim
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                GlassButton {
                                    text: systemOperations.gamePlanActive ? "VYTRIX Jogo ativo" : (root.confirmGamePlan ? "Confirmar ativação" : "Ativar VYTRIX Jogo")
                                    primary: true
                                    enabled: systemOperations.stateReady && !systemOperations.gamePlanActive && !systemOperations.powerRestoreAvailable
                                    onClicked: {
                                        if (root.confirmGamePlan) {
                                            root.confirmGamePlan = false
                                            systemOperations.activateGamePlan()
                                        } else {
                                            root.confirmGamePlan = true
                                        }
                                    }
                                }
                                GlassButton {
                                    text: "Cancelar"
                                    visible: root.confirmGamePlan
                                    onClicked: root.confirmGamePlan = false
                                }
                                GlassButton {
                                    text: "Restaurar plano original"
                                    danger: true
                                    visible: systemOperations.powerRestoreAvailable
                                    enabled: systemOperations.stateReady
                                    onClicked: systemOperations.restorePowerPlan()
                                }
                            }
                        }
                    }

                    GlassCard {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 175
                        hoverable: false
                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 8
                            Text {
                                text: "O que o perfil pode alterar"
                                color: Theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Text {
                                Layout.fillWidth: true
                                text: "• CPU: mínimo/máximo e preferência de desempenho, quando expostos pelo Windows.\n• Núcleos: redução de estacionamento, quando suportada.\n• USB: suspensão seletiva desligada na corrente.\n• PCIe: gestão de poupança de energia desligada na corrente."
                                color: Theme.textDim
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                            }
                            Text {
                                Layout.fillWidth: true
                                text: "Atenção: o perfil pode aumentar o consumo, a temperatura e o ruído das ventoinhas. Não garante mais FPS. Usa-o apenas quando precisas de desempenho e restaura o plano original no fim."
                                color: Theme.warning
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }
            }
        }
    }
}
