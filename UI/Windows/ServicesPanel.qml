import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

// Windows Services dentro de Sistema: análise da máquina real + as três ações principais.
Item {
    id: root

    property string pending: ""        // "comprehensive" | "conservative" | "revert" (à espera de confirmação)
    property string filter: "all"
    readonly property var summary: serviceOptimizer.summary
    readonly property var plan: pending === "comprehensive" || pending === "conservative"
                                ? serviceOptimizer.preview(pending) : ({})
    readonly property bool ready: serviceOptimizer.analysisReady
    readonly property bool canRun: serviceClient.connected && ready && !serviceOptimizer.busy

    Component.onCompleted: if (!serviceOptimizer.analysisReady) serviceOptimizer.analyze()

    function categoryColor(code) {
        return code === "safe" ? Theme.success : code === "optional" ? Theme.warning
             : code === "keep" ? Theme.info : Theme.danger
    }

    ListView {
        id: list
        anchors.fill: parent
        clip: true
        spacing: Theme.sp2
        boundsBehavior: Flickable.StopAtBounds
        interactive: true
        flickableDirection: Flickable.VerticalFlick
        headerPositioning: ListView.InlineHeader
        Controls.ScrollBar.vertical: GlassScrollBar { }
        model: serviceOptimizer.entries

        header: ColumnLayout {
            width: list.width
            spacing: Theme.sp3

            // ---- Resumo da análise ----
            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: summaryCol.implicitHeight + 2 * 20
                hoverable: false
                ColumnLayout {
                    id: summaryCol
                    anchors.fill: parent
                    spacing: Theme.sp2
                    RowLayout {
                        Layout.fillWidth: true
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                text: "Windows Services"
                                color: Theme.text
                                font.pixelSize: Theme.fsLabel
                                font.weight: Font.DemiBold
                            }
                            Text {
                                Layout.fillWidth: true
                                text: "A análise lê os serviços desta máquina e verifica dependências, triggers e hardware. Só os dispensáveis e seguros podem ser desativados."
                                color: Theme.textDim
                                font.pixelSize: Theme.fsCaption
                                wrapMode: Text.WordWrap
                            }
                        }
                        GlassButton {
                            text: serviceOptimizer.analyzing ? "A analisar…" : "Analisar de novo"
                            busy: serviceOptimizer.analyzing
                            enabled: !serviceOptimizer.busy
                            onClicked: { root.pending = ""; serviceOptimizer.analyze() }
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.sp2
                        visible: root.ready
                        Repeater {
                            model: [
                                { t: "Crítico", n: root.summary.critical, c: "critical" },
                                { t: "Manter ativo", n: root.summary.keep, c: "keep" },
                                { t: "Opcional", n: root.summary.optional, c: "optional" },
                                { t: "Seguro de desativar", n: root.summary.safe, c: "safe" }
                            ]
                            delegate: Rectangle {
                                required property var modelData
                                radius: Theme.radiusSm
                                height: 26
                                width: chipText.implicitWidth + 20
                                color: Theme.soft(root.categoryColor(modelData.c))
                                border.width: 1
                                border.color: Theme.soft(root.categoryColor(modelData.c), 0.5)
                                Text {
                                    id: chipText
                                    anchors.centerIn: parent
                                    text: modelData.t + " · " + modelData.n
                                    color: Theme.text
                                    font.pixelSize: Theme.fsCaption
                                    font.weight: Font.Medium
                                }
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: root.ready && root.summary.detected !== ""
                        text: "Detetado nesta máquina: " + root.summary.detected + "."
                        color: Theme.textDim
                        font.pixelSize: Theme.fsCaption
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: root.ready && !root.summary.contextComplete
                        text: "Algumas verificações de hardware falharam: por precaução, os serviços que dependem delas foram preservados."
                        color: Theme.warning
                        font.pixelSize: Theme.fsCaption
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: serviceOptimizer.analysisError !== ""
                        text: serviceOptimizer.analysisError
                        color: Theme.danger
                        font.pixelSize: Theme.fsCaption
                        wrapMode: Text.WordWrap
                    }
                }
            }

            // ---- As três ações principais ----
            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: actionsCol.implicitHeight + 2 * 20
                hoverable: false
                ColumnLayout {
                    id: actionsCol
                    anchors.fill: parent
                    spacing: Theme.sp3

                    Banner {
                        Layout.fillWidth: true
                        kind: "warning"
                        visible: !serviceClient.connected
                        title: "Serviço VYTRIX necessário"
                        text: "Para alterar serviços, instala ou inicia o Serviço VYTRIX no cartão acima. A análise já funciona sem ele."
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: width > 760 ? 3 : 1
                        columnSpacing: Theme.sp3
                        rowSpacing: Theme.sp3

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop
                            spacing: Theme.sp1
                            GlassButton {
                                Layout.fillWidth: true
                                text: "Deactivate All Unnecessary Services"
                                primary: true
                                enabled: root.canRun && root.summary.eligibleComprehensive > 0
                                onClicked: root.pending = "comprehensive"
                            }
                            Text {
                                Layout.fillWidth: true
                                text: "Modo abrangente: " + (root.ready ? root.summary.eligibleComprehensive : 0) + " elegíveis nesta máquina."
                                color: Theme.textDim
                                font.pixelSize: Theme.fsCaption
                                wrapMode: Text.WordWrap
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop
                            spacing: Theme.sp1
                            GlassButton {
                                Layout.fillWidth: true
                                text: "Deactivate Selected Unnecessary Services"
                                enabled: root.canRun && root.summary.eligibleConservative > 0
                                onClicked: root.pending = "conservative"
                            }
                            Text {
                                Layout.fillWidth: true
                                text: "Modo conservador: " + (root.ready ? root.summary.eligibleConservative : 0) + " inequivocamente dispensáveis."
                                color: Theme.textDim
                                font.pixelSize: Theme.fsCaption
                                wrapMode: Text.WordWrap
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop
                            spacing: Theme.sp1
                            GlassButton {
                                Layout.fillWidth: true
                                text: "Revert All"
                                danger: true
                                enabled: serviceClient.connected && !serviceOptimizer.busy && serviceClient.changedServiceCount > 0
                                onClicked: root.pending = "revert"
                            }
                            Text {
                                Layout.fillWidth: true
                                text: serviceClient.changedServiceCount > 0
                                      ? "Repõe só os " + serviceClient.changedServiceCount + " serviços alterados pelo VYTRIX. Não mexe em tarefas, jogos ou energia."
                                      : "Não há serviços alterados pelo VYTRIX."
                                color: Theme.textDim
                                font.pixelSize: Theme.fsCaption
                                wrapMode: Text.WordWrap
                            }
                        }
                    }

                    // ---- Confirmação com resumo ANTES de executar ----
                    Rectangle {
                        Layout.fillWidth: true
                        visible: root.pending !== "" && !serviceOptimizer.busy
                        implicitHeight: confirmCol.implicitHeight + 2 * Theme.sp4
                        radius: Theme.radiusMd
                        color: Theme.soft(root.pending === "revert" ? Theme.danger : Theme.accent)
                        border.width: 1
                        border.color: Theme.soft(root.pending === "revert" ? Theme.danger : Theme.accent, 0.5)

                        ColumnLayout {
                            id: confirmCol
                            anchors.fill: parent
                            anchors.margins: Theme.sp4
                            spacing: Theme.sp2

                            Text {
                                Layout.fillWidth: true
                                text: root.pending === "revert" ? "Reverter serviços alterados pelo VYTRIX"
                                    : root.pending === "comprehensive" ? "Confirmar: modo abrangente" : "Confirmar: modo conservador"
                                color: Theme.text
                                font.pixelSize: Theme.fsLabel
                                font.weight: Font.DemiBold
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: root.pending === "revert"
                                text: "Cada serviço volta ao tipo de arranque original guardado, incluindo o arranque atrasado. Serviços que já estavam desativados antes não são ativados, e serviços que o VYTRIX não alterou não são tocados. Se algum falhar, o registo é mantido para nova tentativa."
                                color: Theme.textDim
                                font.pixelSize: Theme.fsCaption
                                wrapMode: Text.WordWrap
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: root.pending !== "revert"
                                text: (root.plan.willChange || 0) + " serviços serão alterados · "
                                      + (root.plan.protectedCount || 0) + " protegidos (críticos ou a manter) · "
                                      + (root.plan.optionalCount || 0) + " opcionais preservados"
                                      + (root.pending === "conservative" ? " · " + (root.plan.preservedCount || 0) + " seguros ficam só para o modo abrangente" : "")
                                      + " · " + (root.plan.alreadyDisabled || 0) + " já desativados."
                                color: Theme.text
                                font.pixelSize: Theme.fsBody
                                wrapMode: Text.WordWrap
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: root.pending !== "revert"
                                text: "Só o tipo de arranque é alterado. " + (root.plan.willStopNow || 0)
                                      + " serviços em execução serão parados agora (sem paragem em cascata); nos restantes o efeito só acontece no próximo arranque do serviço. A memória não é libertada até o serviço parar."
                                color: Theme.textDim
                                font.pixelSize: Theme.fsCaption
                                wrapMode: Text.WordWrap
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: root.pending !== "revert" && !!root.plan.consequences && root.plan.consequences.length > 0
                                text: "Pode deixar de funcionar: " + (root.plan.consequences ? root.plan.consequences.join(" ") : "")
                                color: Theme.warning
                                font.pixelSize: Theme.fsCaption
                                wrapMode: Text.WordWrap
                            }
                            RowLayout {
                                spacing: Theme.sp2
                                GlassButton {
                                    text: root.pending === "revert" ? "Reverter agora" : "Aplicar"
                                    primary: root.pending !== "revert"
                                    danger: root.pending === "revert"
                                    onClicked: {
                                        const mode = root.pending
                                        root.pending = ""
                                        if (mode === "revert") serviceOptimizer.revertAll()
                                        else serviceOptimizer.apply(mode)
                                    }
                                }
                                GlassButton { text: "Cancelar"; onClicked: root.pending = "" }
                            }
                        }
                    }

                    // ---- Progresso ----
                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: serviceOptimizer.busy && !serviceOptimizer.analyzing
                        spacing: Theme.sp1
                        Text {
                            text: "A processar " + serviceOptimizer.progressDone + " de " + serviceOptimizer.progressTotal + "…"
                            color: Theme.text
                            font.pixelSize: Theme.fsBody
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            height: 6
                            radius: 3
                            color: Theme.hoverFill
                            Rectangle {
                                height: parent.height
                                radius: 3
                                color: Theme.accent
                                width: serviceOptimizer.progressTotal > 0 ? parent.width * serviceOptimizer.progressDone / serviceOptimizer.progressTotal : 0
                                Behavior on width { NumberAnimation { duration: Theme.pressMs } }
                            }
                        }
                    }
                }
            }

            // ---- Resultados e falhas ----
            GlassCard {
                Layout.fillWidth: true
                visible: serviceOptimizer.results.length > 0 && !serviceOptimizer.busy
                Layout.preferredHeight: Math.min(220, resultsCol.implicitHeight + 2 * 20)
                hoverable: false
                ColumnLayout {
                    id: resultsCol
                    anchors.fill: parent
                    spacing: Theme.sp2
                    Text {
                        Layout.fillWidth: true
                        text: serviceOptimizer.resultSummary.revert
                              ? serviceOptimizer.resultSummary.changed + " repostos · " + serviceOptimizer.resultSummary.failed + " com falha"
                              : serviceOptimizer.resultSummary.changed + " alterados (" + serviceOptimizer.resultSummary.stoppedNow
                                + " parados agora, " + serviceOptimizer.resultSummary.nextStart + " só no próximo arranque do serviço) · "
                                + serviceOptimizer.resultSummary.skipped + " já desativados · " + serviceOptimizer.resultSummary.failed + " recusados ou com falha"
                        color: Theme.text
                        font.pixelSize: Theme.fsBody
                        font.weight: Font.DemiBold
                        wrapMode: Text.WordWrap
                    }
                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        interactive: true
                        boundsBehavior: Flickable.StopAtBounds
                        flickableDirection: Flickable.VerticalFlick
                        model: serviceOptimizer.results
                        Controls.ScrollBar.vertical: GlassScrollBar { }
                        delegate: Text {
                            required property var modelData
                            width: ListView.view.width
                            text: (modelData.ok ? (modelData.skipped ? "• " : "✓ ") : "✕ ") + modelData.display + " — " + modelData.message
                            color: modelData.ok ? Theme.textDim : Theme.danger
                            font.pixelSize: Theme.fsCaption
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }

            // ---- Lista da análise ----
            RowLayout {
                Layout.fillWidth: true
                visible: root.ready
                Segmented {
                    options: [
                        { v: "all", t: "Todos" }, { v: "safe", t: "Seguros" }, { v: "optional", t: "Opcionais" },
                        { v: "keep", t: "Manter" }, { v: "critical", t: "Críticos" }
                    ]
                    current: root.filter
                    onPicked: (value) => root.filter = value
                }
                Item { Layout.fillWidth: true }
            }

            EmptyState {
                Layout.fillWidth: true
                visible: !root.ready && !serviceOptimizer.analyzing
                title: "Sem análise"
                text: "Executa a análise para veres os serviços desta máquina."
            }
            Item { Layout.preferredHeight: Theme.sp2 }
        }

        delegate: GlassCard {
            id: card
            required property var modelData
            readonly property bool shown: root.filter === "all" || root.filter === modelData.category
            width: ListView.view.width
            height: shown ? body.implicitHeight + 2 * 14 : 0
            visible: shown
            padding: 14
            hoverable: false

            ColumnLayout {
                id: body
                anchors.fill: parent
                spacing: 4
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.sp2
                    Rectangle { width: 8; height: 8; radius: 4; color: root.categoryColor(card.modelData.category) }
                    Text {
                        Layout.fillWidth: true
                        text: card.modelData.display
                        color: Theme.text
                        font.pixelSize: Theme.fsBody
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Text {
                        text: card.modelData.categoryLabel + (card.modelData.tierLabel !== "" ? " · " + card.modelData.tierLabel : "")
                        color: root.categoryColor(card.modelData.category)
                        font.pixelSize: Theme.fsCaption
                        font.weight: Font.Medium
                    }
                }
                Text {
                    Layout.fillWidth: true
                    text: card.modelData.name + " · " + card.modelData.startLabel + " · " + (card.modelData.running ? "em execução" : "parado")
                          + (card.modelData.triggers > 0 ? " · inicia por trigger" : "")
                          + (card.modelData.thirdParty ? " · terceiros" : "")
                    color: Theme.textFaint
                    font.pixelSize: Theme.fsCaption
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: card.modelData.reasons
                    color: Theme.textDim
                    font.pixelSize: Theme.fsCaption
                    wrapMode: Text.WordWrap
                }
                Text {
                    Layout.fillWidth: true
                    visible: card.modelData.consequence !== "" && card.modelData.category !== "critical"
                    text: "Se desativado: " + card.modelData.consequence
                    color: Theme.warning
                    font.pixelSize: Theme.fsCaption
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
