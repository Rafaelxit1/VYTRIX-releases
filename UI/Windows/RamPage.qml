import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

PageBase {
    id: root

    title: "Memória"
    subtitle: "Mede a memória e as aplicações reais — fecha apenas o que escolheres, com confirmação"

    property string confirmName: ""
    property bool showAll: false

    onVisibleChanged: memoryManager.active = visible
    Component.onCompleted: memoryManager.active = visible

    readonly property color pressureTone: memoryManager.pressureLevel >= 3 ? Theme.danger
        : memoryManager.pressureLevel === 2 ? Theme.warning : memoryManager.pressureLevel === 1 ? Theme.accent : Theme.success
    readonly property var pressureNames: ["Baixa", "Moderada", "Alta", "Crítica"]

    function gb(v) { return memoryManager.hasData ? Number(v).toFixed(1) : "—" }

    Flickable {
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: col.implicitHeight + 8
        boundsBehavior: Flickable.StopAtBounds
        Controls.ScrollBar.vertical: GlassScrollBar { }

        ColumnLayout {
            id: col
            width: parent.width
            spacing: 12

            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                visible: !memoryManager.supported
                hoverable: false
                Text { anchors.fill: parent; verticalAlignment: Text.AlignVCenter; wrapMode: Text.WordWrap
                    text: "As métricas de memória só estão disponíveis no Windows."; color: Theme.warning; font.pixelSize: 12 }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: width > 760 ? 4 : 2
                columnSpacing: 10
                rowSpacing: 10
                StatTile { Layout.fillWidth: true; title: "RAM física"; value: memoryManager.hasData ? memoryManager.totalGb : -1; unit: "GB"; hint: "total instalado"
                    help: "Memória física total reportada pelo Windows (GlobalMemoryStatusEx)." }
                StatTile { Layout.fillWidth: true; title: "Em utilização"; value: memoryManager.hasData ? memoryManager.usedGb : -1; unit: "GB"
                    hint: memoryManager.hasData ? memoryManager.usedPct.toFixed(0) + " % da RAM" : "—"
                    help: "Total menos a memória disponível. Inclui a cache do Windows, que é libertada automaticamente quando as aplicações precisam." }
                StatTile { Layout.fillWidth: true; title: "Disponível"; value: memoryManager.hasData ? memoryManager.availGb : -1; unit: "GB"; hint: "livre + cache reutilizável"
                    tone: Theme.success
                    help: "Memória que o Windows pode dar já a uma aplicação (inclui a lista standby/cache). Memória «livre» a zero é normal e saudável." }
                StatTile { Layout.fillWidth: true; title: "Commit"; value: memoryManager.hasData ? memoryManager.commitUsedGb : -1; unit: "GB"
                    hint: memoryManager.hasData ? "de " + memoryManager.commitLimitGb.toFixed(1) + " GB (" + memoryManager.commitPct.toFixed(0) + " %)" : "—"
                    help: "Memória virtual comprometida (RAM + ficheiro de paginação) face ao limite do sistema. Se se aproximar do limite, as aplicações podem falhar." }
            }

            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 200
                hoverable: false
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "Pressão de memória"; color: Theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                        HelpTip { text: "Calculada com vários indicadores (memória disponível e commit), não com uma percentagem isolada. Não inclui paginação porque o VYTRIX ainda não tem uma métrica fiável dela." }
                        RiskChip { visible: memoryManager.hasData; customText: root.pressureNames[memoryManager.pressureLevel]; customColor: root.pressureTone }
                        Item { Layout.fillWidth: true }
                        Text { text: memoryManager.hasData ? "Atualizado às " + memoryManager.updatedAt : "A medir…"; color: Theme.textDim; font.pixelSize: 11 }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: memoryManager.hasData ? memoryManager.pressureText : "A recolher a primeira medição…"
                        color: Theme.textDim; font.pixelSize: 11; wrapMode: Text.WordWrap
                    }
                    RttChart {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        unit: "%"
                        emptyText: "A recolher histórico (uma medição a cada 3 s com esta página aberta)"
                        lineColor: Theme.accent
                        lineColor2: Theme.warning
                        values: { var a = []; for (var i = 0; i < memoryManager.history.length; ++i) a.push(memoryManager.history[i].used); return a }
                        values2: { var b = []; for (var j = 0; j < memoryManager.history.length; ++j) b.push(memoryManager.history[j].commit); return b }
                    }
                    Text { text: "Linha roxa: RAM em utilização · linha laranja: commit"; color: Theme.textDim; font.pixelSize: 11 }
                }
            }

            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 62
                visible: memoryManager.lastAction !== ""
                hoverable: false
                Text { anchors.fill: parent; verticalAlignment: Text.AlignVCenter; wrapMode: Text.WordWrap
                    text: memoryManager.lastAction; color: Theme.text; font.pixelSize: 12 }
            }

            RowLayout {
                Layout.fillWidth: true
                Text { text: "Aplicações por memória (Working Set)"; color: Theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                HelpTip { text: "Working Set = parte da memória de cada aplicação que está agora na RAM. «Privada» é a que não é partilhada. Aplicações com vários processos (ex.: navegadores) são somadas." }
                Item { Layout.fillWidth: true }
                Text { text: "Só aplicações com janela"; color: Theme.textDim; font.pixelSize: 11 }
                GlassToggle { status: root.showAll ? "off" : "on"; onToggleRequested: (w) => root.showAll = !w }
                GlassButton { text: "Analisar agora"; primary: true; enabled: !memoryManager.busy; onClicked: memoryManager.refresh() }
            }

            Repeater {
                model: memoryManager.processes
                delegate: GlassCard {
                    required property var modelData
                    visible: root.showAll || modelData.hasWindow
                    Layout.fillWidth: true
                    Layout.preferredHeight: visible ? (root.confirmName === modelData.id ? 112 : 62) : 0
                    hoverable: false
                    padding: 12
                    Behavior on Layout.preferredHeight { NumberAnimation { duration: Theme.fast } }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 8
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Text {
                                    text: modelData.name + (modelData.count > 1 ? "  ×" + modelData.count : "")
                                    color: Theme.text; font.pixelSize: 13; font.weight: Font.DemiBold; elide: Text.ElideRight
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.accessDenied ? "Acesso não permitido às métricas deste processo"
                                        : modelData.workingMb.toFixed(0) + " MB em RAM · " + modelData.privateMb.toFixed(0) + " MB privada · CPU " + modelData.cpuPct.toFixed(1) + " %"
                                          + (modelData.publisher !== "" ? " · " + modelData.publisher : "")
                                          + (modelData.serviceHost && modelData.services !== "" ? " · serviços: " + modelData.services : "")
                                    color: Theme.textDim; font.pixelSize: 11; elide: Text.ElideRight
                                }
                            }
                            RiskChip { visible: modelData.foreground; customText: "Em primeiro plano"; customColor: Theme.accent }
                            RiskChip { visible: modelData.isProtected; customText: "Protegido"; customColor: Theme.danger }
                            RiskChip { visible: modelData.serviceHost && !modelData.isProtected; customText: "Serviço"; customColor: Theme.info }
                            RiskChip { visible: modelData.suspicious; customText: "Identidade a verificar"; customColor: Theme.warning }
                            RiskChip { visible: modelData.autostart; customText: "Arranca com o Windows"; customColor: Theme.textDim }
                            RiskChip { visible: !modelData.hasWindow && !modelData.isProtected && !modelData.serviceHost; customText: "Segundo plano"; customColor: Theme.textDim }
                            GlassButton {
                                text: "Fechar…"
                                visible: modelData.canClose
                                enabled: !memoryManager.busy
                                onClicked: root.confirmName = root.confirmName === modelData.id ? "" : modelData.id
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            visible: root.confirmName === modelData.id
                            spacing: 10
                            Text {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: 11
                                color: Theme.warning
                                text: "Vai ser pedido o fecho normal a " + modelData.name + " (" + modelData.path + "). Alterações não guardadas podem perder-se; se a aplicação pedir para guardar, o VYTRIX não força o fecho."
                                    + (modelData.foreground ? " Está em primeiro plano." : "")
                            }
                            GlassButton { text: "Confirmar fecho"; danger: true; onClicked: { var n = modelData.id; root.confirmName = ""; memoryManager.closeGroup(n) } }
                            GlassButton { text: "Cancelar"; onClicked: root.confirmName = "" }
                        }
                    }
                }
            }

            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 104
                hoverable: false
                RowLayout {
                    anchors.fill: parent
                    spacing: 12
                    ColumnLayout {
                        Layout.fillWidth: true
                        Text { text: "Libertar recursos do VYTRIX"; color: Theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: Theme.textDim; font.pixelSize: 11
                            text: "Apaga apenas cache e ficheiros temporários do próprio VYTRIX (reconstruíveis). Não esvazia a memória do Windows nem de outras aplicações: o VYTRIX não usa EmptyWorkingSet em massa nem termina processos. A memória disponível varia com a atividade do Windows; uma variação após uma operação não prova causa."
                        }
                    }
                    GlassButton { text: "Limpar temporários VYTRIX"; onClicked: memoryManager.cleanOwnTemp() }
                }
            }
        }
    }
}
