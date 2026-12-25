import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

PageBase {
    id: root

    title: "Conexões"
    subtitle: "Perfis de jogos e análise da rota até um destino"

    property string selectedId: ""
    property string formMode: ""          // "" | "new" | "edit"
    property string formExe: ""
    property string formName: ""
    property string formGroup: ""
    property string formTargets: ""
    property string testTarget: ""
    property bool hideSensitive: true

    readonly property var a: connections.analysis
    readonly property bool hasAnalysis: a.ok === true
    readonly property var tsA: a.targetStats || ({})
    readonly property var cmp: a.comparison || ({})
    readonly property color diagTone: a.diagnosis && a.diagnosis.level === "ok" ? Theme.success
        : a.diagnosis && a.diagnosis.level === "bad" ? Theme.danger : a.diagnosis && a.diagnosis.level === "warn" ? Theme.warning : Theme.textDim

    function selectedProfile() {
        for (var i = 0; i < connections.profiles.length; ++i)
            if (connections.profiles[i].id === selectedId) return connections.profiles[i]
        return null
    }
    function selectProfile(p) {
        selectedId = p.id
        testTarget = (p.targets && p.targets.length > 0) ? p.targets[0] : ""
    }
    function openForm(mode, p) {
        formMode = mode
        formExe = p ? p.exe : ""
        formName = p ? p.name : ""
        formGroup = p ? p.group : ""
        formTargets = p && p.targets ? p.targets.join(", ") : ""
        nameBox.text = formName; groupBox.text = formGroup; targetsBox.text = formTargets
    }
    function fmt(v) { return v !== undefined && v >= 0 ? Number(v).toFixed(1) : "—" }

    Flickable {
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: col.implicitHeight + 8
        boundsBehavior: Flickable.StopAtBounds
        interactive: true
        flickableDirection: Flickable.VerticalFlick
        Controls.ScrollBar.vertical: GlassScrollBar { }

        ColumnLayout {
            id: col
            width: parent.width
            spacing: Theme.sp3

            // ---------- Conexões ----------
            RowLayout {
                Layout.fillWidth: true
                Text { text: "Conexões"; color: Theme.text; font.pixelSize: Theme.fsSection; font.weight: Font.DemiBold }
                Item { Layout.fillWidth: true }
                GlassButton { text: "+ Adicionar"; primary: true; onClicked: root.openForm("new", null) }
            }

            // Estado vazio
            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 150
                visible: connections.profiles.length === 0 && root.formMode === ""
                hoverable: false
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -20
                    radius: Theme.radius
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.30) }
                        GradientStop { position: 1.0; color: "transparent" }
                    }
                }
                RowLayout {
                    anchors.fill: parent
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Text { text: "Pronto para analisar?"; color: Theme.text; font.pixelSize: 20; font.weight: Font.DemiBold }
                        Text {
                            Layout.fillWidth: true
                            text: "Adiciona um jogo ou aplicação e guarda os destinos que queres testar. O VYTRIX analisa a rota local e mede a latência — não assume servidores de jogos nem encaminha o tráfego do processo."
                            color: Theme.textDim; font.pixelSize: 12; wrapMode: Text.WordWrap
                        }
                    }
                    GlassButton { text: "+ Adicionar"; primary: true; onClicked: root.openForm("new", null) }
                }
            }

            // Formulário
            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 262
                visible: root.formMode !== ""
                hoverable: false
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8
                    Text { text: root.formMode === "new" ? "Novo perfil" : "Editar perfil"; color: Theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: root.formMode === "new"
                        Text { Layout.fillWidth: true; text: root.formExe !== "" ? root.formExe : "Nenhum executável escolhido"; color: root.formExe !== "" ? Theme.text : Theme.textDim; font.pixelSize: 11; elide: Text.ElideMiddle }
                        GlassButton { text: "Escolher .exe…"; onClicked: { var p = connections.pickExecutable(); if (p !== "") { root.formExe = p; if (nameBox.text === "") { var n = p.split(/[\\/]/).pop(); nameBox.text = n.replace(/\.exe$/i, "") } } } }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        InputBox { id: nameBox; Layout.fillWidth: true; placeholder: "Nome do perfil"; maxLength: 60 }
                        InputBox { id: groupBox; Layout.preferredWidth: 180; placeholder: "Grupo (opcional)"; maxLength: 40 }
                    }
                    InputBox { id: targetsBox; Layout.fillWidth: true; placeholder: "Destinos de teste (hostnames ou IPs separados por vírgula; opcional)" }
                    Text {
                        Layout.fillWidth: true
                        text: "Os destinos de jogos variam por região, sessão e fornecedor: o VYTRIX não assume IPs fixos. Indica um endpoint que conheças ou usa o teste ao gateway/um host público."
                        color: Theme.textDim; font.pixelSize: 11; wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        GlassButton { text: "Cancelar"; onClicked: root.formMode = "" }
                        GlassButton {
                            text: "Guardar"; primary: true
                            enabled: root.formMode === "edit" || root.formExe !== ""
                            onClicked: {
                                if (root.formMode === "new") {
                                    var id = connections.addProfile(nameBox.text, root.formExe, groupBox.text, targetsBox.text)
                                    if (id !== "") { root.formMode = ""; for (var i = 0; i < connections.profiles.length; ++i) if (connections.profiles[i].id === id) root.selectProfile(connections.profiles[i]) }
                                } else if (connections.updateProfile(root.selectedId, nameBox.text, groupBox.text, targetsBox.text)) {
                                    root.formMode = ""
                                    root.selectProfile(root.selectedProfile())
                                }
                            }
                        }
                    }
                }
            }

            Repeater {
                model: connections.profiles
                delegate: GlassCard {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredHeight: 68
                    hoverable: true
                    padding: 12
                    RowLayout {
                        anchors.fill: parent
                        spacing: 12
                        Rectangle {
                            Layout.preferredWidth: 40; Layout.preferredHeight: 40; radius: 12
                            color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, root.selectedId === modelData.id ? 0.38 : 0.16)
                            Text { anchors.centerIn: parent; text: modelData.name.charAt(0).toUpperCase(); color: Theme.text; font.pixelSize: 17; font.weight: Font.Bold }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true; spacing: 1
                            RowLayout {
                                spacing: 8
                                Text { text: modelData.name; color: Theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                                RiskChip { visible: modelData.group !== ""; customText: modelData.group; customColor: Theme.accent }
                            }
                            Text {
                                Layout.fillWidth: true; elide: Text.ElideMiddle; font.pixelSize: 11; color: Theme.textDim
                                text: (modelData.targets && modelData.targets.length > 0 ? "Destinos: " + modelData.targets.join(", ") : "Sem destinos guardados")
                                    + "  ·  " + modelData.exe
                            }
                        }
                        GlassButton { text: root.selectedId === modelData.id ? "Selecionado" : "Selecionar"; primary: root.selectedId === modelData.id; onClicked: root.selectProfile(modelData) }
                        GlassButton { text: "Editar"; onClicked: { root.selectProfile(modelData); root.openForm("edit", modelData) } }
                        GlassButton { text: "Remover"; danger: true; onClicked: { if (root.selectedId === modelData.id) root.selectedId = ""; connections.removeProfile(modelData.id) } }
                    }
                }
            }

            // ---------- Análise ----------
            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 150
                hoverable: false
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: root.selectedProfile() ? "Aplicação: " + root.selectedProfile().name + " (perfil local)" : "Análise da rota"; color: Theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                        HelpTip { text: "Consulta a rota local preferida do Windows para o destino (GetBestRoute2), mede o gateway e o destino por ICMP e, se houver mais de uma interface funcional, compara-as. É só leitura." }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        InputBox {
                            id: testBox
                            Layout.fillWidth: true
                            text: root.testTarget
                            placeholder: "Destino de teste: hostname ou IP"
                            onEdited: root.testTarget = text
                            onAccepted: if (!connections.busy && root.testTarget !== "") connections.analyze(root.testTarget)
                        }
                        GlassButton { text: "1.1.1.1"; onClicked: { root.testTarget = "1.1.1.1"; testBox.text = "1.1.1.1" } }
                        GlassButton { text: "8.8.8.8"; onClicked: { root.testTarget = "8.8.8.8"; testBox.text = "8.8.8.8" } }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        GlassButton { text: connections.busy ? "A analisar…" : "Analisar rota"; primary: true; enabled: !connections.busy && root.testTarget !== ""; onClicked: connections.analyze(root.testTarget) }
                        GlassButton { text: "Cancelar"; visible: connections.busy; onClicked: connections.cancel() }
                        Item { Layout.fillWidth: true }
                        Text { visible: connections.busy; text: connections.status; color: Theme.textDim; font.pixelSize: 11 }
                    }
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 4; radius: 2
                        visible: connections.busy
                        color: Theme.chip
                        Rectangle { width: parent.width * connections.progress; height: parent.height; radius: 2; color: Theme.accent
                            Behavior on width { NumberAnimation { duration: Theme.fast } } }
                    }
                }
            }

            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 60
                visible: !connections.busy && connections.analysis.ok === false && connections.analysis.error !== undefined
                hoverable: false
                Text { anchors.fill: parent; verticalAlignment: Text.AlignVCenter; wrapMode: Text.WordWrap; color: Theme.warning; font.pixelSize: 12; text: connections.analysis.error || "" }
            }

            // Resultado
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10
                visible: root.hasAnalysis

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 128
                    hoverable: false
                    Text {
                        anchors.fill: parent
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                        lineHeight: 1.2
                        color: Theme.textDim
                        text: "Medido em " + root.a.measuredAt
                            + "\nDestino: " + root.a.target + (root.a.resolvedIp !== root.a.target ? " → " + root.a.resolvedIp : "") + "  ·  Tipo: " + root.a.targetKind
                            + "\nInterface da rota local: " + (root.a.adapterName ? root.a.adapterName + " (" + root.a.adapterType + ")" : "não identificada")
                            + "  ·  Gateway: " + (root.a.gateway ? root.a.gateway : "destino diretamente ligado")
                            + "  ·  IP de origem: " + (root.a.sourceAddress || "—")
                            + "\nMétrica da rota: " + root.a.metric + "  ·  Rotas na tabela local: " + (root.a.routeCount >= 0 ? root.a.routeCount : "n/d")
                            + (root.a.viaVpn ? "\nAtenção: a rota passa por um adaptador que parece ser VPN; o resultado inclui o túnel." : "")
                            + (root.a.viaVirtual ? "\nAtenção: a rota passa por um adaptador virtual." : "")
                    }
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: width > 700 ? 4 : 2
                    columnSpacing: 10; rowSpacing: 10
                    StatTile { Layout.fillWidth: true; title: "RTT mediano"; value: root.tsA.medianMs; unit: "ms"; hint: "12 sondas ICMP" }
                    StatTile { Layout.fillWidth: true; title: "P95"; value: root.tsA.p95Ms; unit: "ms"; hint: "percentil 95" }
                    StatTile { Layout.fillWidth: true; title: "Jitter VYTRIX"; value: root.tsA.jitterMs; unit: "ms"; hint: "média |RTT[i] − RTT[i−1]|"
                        help: "Média do valor absoluto da diferença entre RTTs válidos consecutivos. Métrica própria do VYTRIX; não equivale a todas as definições de jitter (RFC 3393)." }
                    StatTile { Layout.fillWidth: true; title: "Perda observada"; value: root.tsA.lossPct; unit: "%"; hint: "sondas sem resposta ICMP"
                        tone: root.tsA.lossPct > 2 ? Theme.warning : Theme.text
                        help: "Percentagem de sondas sem resposta em 1 s. É «sem resposta ICMP»: pode ser bloqueio do destino, não perda real do jogo." }
                }

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 70
                    hoverable: false
                    Text {
                        anchors.fill: parent; verticalAlignment: Text.AlignVCenter; wrapMode: Text.WordWrap; font.pixelSize: 12; color: root.diagTone
                        text: (root.a.diagnosis ? root.a.diagnosis.text : "")
                    }
                }

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: root.cmp.state === "compared" ? 150 + (root.cmp.rows ? root.cmp.rows.length * 34 : 0) : 78
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 6
                        Text { text: "Comparação entre interfaces locais"; color: Theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize: 11; color: Theme.textDim; text: root.cmp.text || "" }
                        Repeater {
                            model: root.cmp.rows || []
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                Text { Layout.preferredWidth: 220; elide: Text.ElideRight; color: Theme.text; font.pixelSize: 12
                                    text: modelData.name + " (" + modelData.type + ")" }
                                Text { Layout.fillWidth: true; color: Theme.textDim; font.pixelSize: 11
                                    text: "3 rondas (mediana): " + modelData.rounds.map(function (v) { return v >= 0 ? v.toFixed(1) + " ms" : "sem resposta" }).join(" · ") }
                                RiskChip { visible: modelData.current; customText: "Rota atual"; customColor: Theme.accent }
                                RiskChip { visible: modelData.better; customText: "Consistentemente melhor"; customColor: Theme.success }
                            }
                        }
                        Text { Layout.fillWidth: true; visible: root.cmp.caveat !== undefined; wrapMode: Text.WordWrap; font.pixelSize: 11; color: Theme.warning; text: root.cmp.caveat || "" }
                    }
                }

                // Percurso e exportação
                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 330
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 8
                        RowLayout {
                            Layout.fillWidth: true
                            Text { text: "Saltos do percurso"; color: Theme.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                            HelpTip { text: "Só corre quando pedes, com tempo limite e cancelamento. Um salto que não responde ou mostra perda não prova que esse router perca tráfego: muitos limitam ICMP. A perda só é relevante se continuar até ao destino final." }
                            Item { Layout.fillWidth: true }
                            GlassButton { text: "tracert"; enabled: !connections.traceRunning; onClicked: connections.runTrace("tracert", root.a.resolvedIp) }
                            GlassButton { text: "pathping (lento)"; enabled: !connections.traceRunning; onClicked: connections.runTrace("pathping", root.a.resolvedIp) }
                            GlassButton { text: "Parar"; danger: true; visible: connections.traceRunning; onClicked: connections.cancel() }
                        }
                        Rectangle {
                            Layout.fillWidth: true; Layout.fillHeight: true
                            radius: 10; color: Qt.rgba(0, 0, 0, Theme.dark ? 0.28 : 0.06); border.width: 1; border.color: Theme.glassBorder
                            Flickable {
                                id: traceFlick
                                anchors.fill: parent; anchors.margins: 8; clip: true
                                contentWidth: width
                                contentHeight: traceText.implicitHeight
                                boundsBehavior: Flickable.StopAtBounds
                                interactive: true
                                flickableDirection: Flickable.VerticalFlick
                                Controls.ScrollBar.vertical: GlassScrollBar { }
                                onContentHeightChanged: contentY = Math.max(0, contentHeight - height)
                                Text {
                                    id: traceText
                                    width: parent.width
                                    text: connections.traceOutput !== "" ? connections.traceOutput : "Sem percurso executado."
                                    font.family: "Consolas"; font.pixelSize: 11; color: Theme.text; wrapMode: Text.WrapAnywhere
                                }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Item { Layout.fillWidth: true }
                            Text { text: "Ocultar IPs privados"; color: Theme.textDim; font.pixelSize: 11 }
                            GlassToggle { status: root.hideSensitive ? "on" : "off"; onToggleRequested: (w) => root.hideSensitive = w }
                            GlassButton { text: "Exportar análise (JSON)"; onClicked: connections.exportAnalysis(root.hideSensitive) }
                        }
                    }
                }
            }
        }
    }
}
