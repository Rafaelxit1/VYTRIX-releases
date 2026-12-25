import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

// Rota de jogos: rota direta e interfaces locais, sem relays nem routing por aplicação.
PageBase {
    id: root

    title: "Rota de jogos"
    subtitle: "Mede a ligação ao jogo e só muda de rota quando prova que melhorou"

    property string tab: "dash"
    property var pending: null            // { candidateId, destination, preview }
    readonly property var cs: routeEngine.currentStats
    readonly property bool hasStats: cs && cs.hasRtt === true
    function healthText(h) {
        var m = {
            Idle: "Parado",
            Stable: "Estável",
            Degraded: "Degradada",
            Switching: "A trocar",
            Restoring: "A repor",
            Unavailable: "Indisponível"
        };
        return m[h] || h || "";
    }
    function modeName(m) {
        var n = {
            "Direct": "Ligação direta",
            "Local Interface": "Interface local",
            "Relay": "Relay"
        };
        return n[m] || m || "";
    }
    function supportName(s) {
        return s === "Monitoring only" ? "Só monitorização" : (s === "Not configured" ? "Por configurar" : (s || ""));
    }
    function fmt(v) {
        return v !== undefined && v >= 0 ? Number(v).toFixed(1) : "—";
    }
    readonly property color healthColor: routeEngine.routeHealth === "Stable" ? Theme.success : routeEngine.routeHealth === "Degraded" ? Theme.warning : routeEngine.routeHealth === "Switching" || routeEngine.routeHealth === "Restoring" ? Theme.accent : routeEngine.routeHealth === "Unavailable" ? Theme.danger : Theme.textDim

    Flickable {
        anchors.fill: parent
        anchors.topMargin: 4
        clip: true
        contentWidth: width
        contentHeight: col.implicitHeight + 8
        boundsBehavior: Flickable.StopAtBounds
        interactive: true
        flickableDirection: Flickable.VerticalFlick
        Controls.ScrollBar.vertical: GlassScrollBar {}

        ColumnLayout {
            id: col
            width: parent.width
            spacing: Theme.sp3

            Segmented {
                Layout.alignment: Qt.AlignLeft
                current: root.tab
                options: [
                    {
                        v: "dash",
                        t: "Painel"
                    },
                    {
                        v: "history",
                        t: "Histórico"
                    },
                    {
                        v: "settings",
                        t: "Definições"
                    }
                ]
                onPicked: v => root.tab = v
            }

            // ======================= DASHBOARD =======================
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 12
                visible: root.tab === "dash"

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 154
                    hoverable: false
                    RowLayout {
                        anchors.fill: parent
                        spacing: 16
                        Rectangle {
                            Layout.preferredWidth: 96
                            Layout.preferredHeight: 96
                            radius: 22
                            color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.22)
                            border.width: 1
                            border.color: Theme.accent
                            Text {
                                anchors.centerIn: parent
                                text: "F"
                                color: Theme.text
                                font.pixelSize: 42
                                font.weight: Font.Bold
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            RowLayout {
                                spacing: 8
                                Text {
                                    text: routeEngine.game.name
                                    color: Theme.text
                                    font.pixelSize: 20
                                    font.weight: Font.DemiBold
                                }
                                RiskChip {
                                    customText: root.supportName(routeEngine.game.support)
                                    customColor: routeEngine.game.support === "Not configured" ? Theme.warning : Theme.accent
                                }
                                HelpTip {
                                    text: "Estado de suporte do VYTRIX para este jogo. «Monitoring only» = só mede e recomenda; as rotas só mudam se ativares os controlos nas Definições e tiveres administrador. " + (routeEngine.game.compat || "")
                                }
                            }
                            Text {
                                text: "Arranque: " + routeEngine.game.launchMethod
                                color: Theme.textDim
                                font.pixelSize: 12
                            }
                            Text {
                                text: routeEngine.game.running ? "Processo validado · PID " + routeEngine.game.pid : "Jogo não está em execução"
                                color: routeEngine.game.running ? Theme.success : Theme.textDim
                                font.pixelSize: 12
                            }
                            Text {
                                text: routeEngine.modeText
                                color: Theme.textDim
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                        ColumnLayout {
                            spacing: 8
                            GlassButton {
                                text: routeEngine.game.running ? "A decorrer" : "Jogar"
                                primary: true
                                enabled: !routeEngine.game.running && routeEngine.available
                                onClicked: routeEngine.play(routeEngine.game.id)
                            }
                            GlassButton {
                                text: "Localizar jogo…"
                                onClicked: routeEngine.pickGameExecutable(routeEngine.game.id)
                            }
                        }
                    }
                }

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 118
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 6
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "Prioridade local do jogo"
                                color: Theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            HelpTip {
                                text: "Marca o tráfego do Fortnite e dos jogos em execução com DSCP 46 através de políticas QoS do Windows. Netflix, browsers e o resto da ligação ficam sem marcação. Não usa servidores externos e pode ser revertido."
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                            GlassToggle {
                                status: networkManager.gameTrafficPriority ? "on" : "off"
                                enabled: networkManager.isAdmin && networkManager.stateReady
                                onToggleRequested: wanted => networkManager.setGameTrafficPriority(wanted)
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: Theme.textDim
                            font.pixelSize: 11
                            text: networkManager.gameTrafficStatus + " Precisa de administrador. O streaming continua a funcionar na mesma ligação."
                        }
                    }
                }

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 128
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 6
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "Sessão"
                                color: Theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            RiskChip {
                                customText: root.healthText(routeEngine.routeHealth)
                                customColor: root.healthColor
                            }
                            RiskChip {
                                customText: root.modeName(routeEngine.routeMode)
                                customColor: Theme.accent
                            }
                            HelpTip {
                                text: "Direct = o Windows usa a ligação normal. Local Interface = existe uma rota gerida pelo VYTRIX (confirmada na tabela de rotas). Relay não existe nesta versão."
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                            GlassButton {
                                text: "Testar rota"
                                enabled: routeEngine.available && !routeEngine.busy
                                onClicked: routeEngine.testRoute()
                            }
                            GlassButton {
                                text: "Parar sessão"
                                enabled: routeEngine.sessionState !== "Idle"
                                onClicked: routeEngine.stopSession()
                            }
                        }
                        Text {
                            text: routeEngine.sessionText
                            color: Theme.text
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: Theme.textDim
                            font.pixelSize: 11
                            text: routeEngine.statusLine !== "" ? routeEngine.statusLine : routeEngine.target.host !== undefined ? ("Destino de diagnóstico: " + routeEngine.target.host + " (" + routeEngine.target.ip + ") · " + routeEngine.target.sessionServer) : "Sem destino em medição."
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    StatTile {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 92
                        title: "RTT mediano"
                        unit: "ms"
                        value: root.hasStats ? root.cs.medianMs : -1
                        hint: "destino de diagnóstico"
                        help: "Medido por ICMP até ao destino de diagnóstico, pelo caminho atualmente em uso."
                    }
                    StatTile {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 92
                        title: "P95"
                        unit: "ms"
                        value: root.hasStats ? root.cs.p95Ms : -1
                        hint: "95% das respostas"
                    }
                    StatTile {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 92
                        title: "Jitter"
                        unit: "ms"
                        value: root.hasStats ? root.cs.jitterMs : -1
                        hint: "média |RTT[i]−RTT[i−1]|"
                    }
                    StatTile {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 92
                        title: "Perda observada"
                        unit: "%"
                        value: (root.cs && root.cs.sent > 0) ? root.cs.lossPct : -1
                        hint: root.cs && root.cs.sent ? (root.cs.sent - root.cs.received) + " sem resposta de " + root.cs.sent : "sem medições"
                        tone: root.cs && root.cs.lossPct > 2 ? Theme.warning : Theme.text
                    }
                }

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 200
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "RTT do caminho atual"
                                color: Theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                            Text {
                                text: root.cs && root.cs.updatedAt ? "Atualizado às " + root.cs.updatedAt + " · método " + root.cs.method : ""
                                color: Theme.textDim
                                font.pixelSize: 11
                            }
                        }
                        RttChart {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            values: routeEngine.series
                        }
                    }
                }

                // Recomendação (nunca confundida com rota ativa)
                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: routeEngine.recommendation.candidateId !== undefined ? 132 : 0
                    visible: routeEngine.recommendation.candidateId !== undefined
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 4
                        RowLayout {
                            spacing: 8
                            Text {
                                text: "Alternativa medida"
                                color: Theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            RiskChip {
                                customText: "Recomendação — não aplicada"
                                customColor: Theme.warning
                            }
                        }
                        Text {
                            text: (routeEngine.recommendation.label || "") + " · " + (routeEngine.recommendation.improvement || "")
                            color: Theme.text
                            font.pixelSize: 13
                        }
                        Text {
                            text: routeEngine.recommendation.reason || ""
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        RowLayout {
                            spacing: 8
                            GlassButton {
                                text: "Use This Route…"
                                primary: true
                                enabled: routeEngine.recommendation.canApply === true && !routeEngine.busy
                                onClicked: {
                                    var p = routeEngine.previewRoute(routeEngine.recommendation.candidateId, routeEngine.target.ip);
                                    root.pending = {
                                        candidateId: routeEngine.recommendation.candidateId,
                                        destination: routeEngine.target.ip,
                                        preview: p
                                    };
                                }
                            }
                            Text {
                                visible: routeEngine.recommendation.canApply !== true
                                text: !routeEngine.isAdmin ? "Precisa de administrador." : "Ativa «Prefer Local Interface» nas Definições."
                                color: Theme.textDim
                                font.pixelSize: 11
                            }
                        }
                    }
                }

                // Pré-visualização / confirmação
                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: root.pending ? 214 : 0
                    visible: root.pending !== null
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 4
                        Text {
                            text: "Pré-visualização da rota"
                            color: Theme.text
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Text {
                            visible: root.pending && root.pending.preview.ok !== true
                            text: root.pending ? (root.pending.preview.error || "") : ""
                            color: Theme.danger
                            font.pixelSize: 12
                        }
                        Text {
                            visible: root.pending && root.pending.preview.ok === true
                            color: Theme.text
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                            text: root.pending && root.pending.preview.ok ? ("Será criada a rota host " + root.pending.preview.destination + " via " + root.pending.preview.nextHop + " na interface «" + root.pending.preview.interface + "» (origem " + root.pending.preview.sourceIp + ", métrica " + root.pending.preview.metric + ").") : ""
                        }
                        Text {
                            visible: root.pending && root.pending.preview.ok === true
                            text: root.pending ? (root.pending.preview.scope || "") : ""
                            color: Theme.warning
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Text {
                            visible: root.pending && root.pending.preview.ok === true
                            text: root.pending ? (root.pending.preview.warning || "") : ""
                            color: Theme.warning
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Text {
                            text: "Só fica ativa se o Windows confirmar a rota, os contadores da interface mostrarem o tráfego e o destino medir melhor; senão é revertida."
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        RowLayout {
                            spacing: 8
                            GlassButton {
                                text: "Confirmar e aplicar"
                                primary: true
                                enabled: root.pending && root.pending.preview.ok === true && !routeEngine.busy
                                onClicked: {
                                    routeEngine.useRoute(root.pending.candidateId, root.pending.destination);
                                    root.pending = null;
                                }
                            }
                            GlassButton {
                                text: "Cancelar"
                                onClicked: root.pending = null
                            }
                        }
                    }
                }

                // Rotas geridas + ações de segurança
                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 92 + routeEngine.managedRoutes.length * 22
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 6
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "Rotas geridas pelo VYTRIX"
                                color: Theme.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            HelpTip {
                                text: "Só rotas host (/32) criadas pelo VYTRIX, guardadas num ledger. O restauro remove apenas estas, nunca rotas do utilizador, de VPNs ou do Windows. São rotas ativas (não persistentes): desaparecem ao reiniciar o Windows."
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                            GlassButton {
                                text: "Restaurar rota anterior"
                                enabled: routeEngine.managedRoutes.length > 0 && !routeEngine.busy
                                onClicked: routeEngine.restorePreviousRoute()
                            }
                            GlassButton {
                                text: "Parar todas as rotas"
                                danger: true
                                enabled: !routeEngine.busy
                                onClicked: routeEngine.stopAllRouting()
                            }
                        }
                        Text {
                            visible: routeEngine.managedRoutes.length === 0
                            text: "Nenhuma rota gerida. A ligação direta está intacta."
                            color: Theme.textDim
                            font.pixelSize: 12
                        }
                        Repeater {
                            model: routeEngine.managedRoutes
                            delegate: Text {
                                required property var modelData
                                text: modelData.destination + "/" + modelData.prefixLen + " via " + modelData.nextHop + " · criada às " + modelData.createdAt
                                color: Theme.text
                                font.pixelSize: 12
                            }
                        }
                    }
                }
            }

            // ======================= HISTÓRICO =======================
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8
                visible: root.tab === "history"
                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: "Eventos reais"
                        color: Theme.text
                        font.pixelSize: 17
                        font.weight: Font.DemiBold
                    }
                    Item {
                        Layout.fillWidth: true
                    }
                    GlassButton {
                        text: "Limpar histórico"
                        onClicked: routeEngine.clearHistory()
                    }
                }
                Repeater {
                    model: routeEngine.history.slice().reverse().slice(0, 60)
                    delegate: GlassCard {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredHeight: (modelData.before !== "" || modelData.after !== "") ? 84 : 66
                        hoverable: false
                        padding: 12
                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 2
                            RowLayout {
                                spacing: 8
                                Text {
                                    text: modelData.time
                                    color: Theme.textDim
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: modelData.title
                                    color: Theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                }
                            }
                            Text {
                                text: modelData.detail
                                color: Theme.textDim
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Text {
                                visible: modelData.before !== "" || modelData.after !== ""
                                text: "Antes: " + modelData.before + "  →  Depois: " + modelData.after
                                color: Theme.text
                                font.pixelSize: 11
                            }
                        }
                    }
                }
                Text {
                    visible: routeEngine.history.length === 0
                    text: "Ainda não há eventos."
                    color: Theme.textDim
                    font.pixelSize: 13
                }

                Text {
                    text: "Máquina de estados da sessão"
                    color: Theme.text
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    topPadding: 10
                }
                Repeater {
                    model: routeEngine.sessionLog.slice(0, 30)
                    delegate: Text {
                        required property var modelData
                        text: modelData.time + "  " + modelData.from + " → " + modelData.to + "  ·  " + modelData.reason + (modelData.result !== "ok" ? "  [" + modelData.result + "]" : "")
                        color: Theme.textDim
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }

            // ======================= DEFINIÇÕES =======================
            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: setCol.implicitHeight + 40
                visible: root.tab === "settings"
                hoverable: false
                ColumnLayout {
                    id: setCol
                    anchors.fill: parent
                    spacing: 0
                    Text {
                        text: "Network Routing"
                        color: Theme.text
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        bottomPadding: 6
                    }
                    Text {
                        text: "O toggle é a preferência guardada; o chip é o estado real. Sem dependência (administrador, relay, driver) a função fica bloqueada."
                        color: Theme.textDim
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        bottomPadding: 8
                    }
                    NetworkRoutingRows {
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }
}
