import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

PageBase {
    id: root

    title: "Memória"
    subtitle: "Limpeza segura de RAM: apara working sets sem fechar aplicações"

    property string confirmName: ""
    property bool showAll: false
    property bool addingExclusion: false
    property string exclusionDraft: ""

    onVisibleChanged: memoryManager.active = visible
    Component.onCompleted: memoryManager.active = visible

    function gb(v) {
        return memoryManager.hasData ? Number(v).toFixed(1) : "—";
    }
    readonly property real usedRatio: memoryManager.hasData && memoryManager.totalGb > 0 ? Math.max(0, Math.min(1, memoryManager.usedGb / memoryManager.totalGb)) : 0

    Flickable {
        anchors.fill: parent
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
            spacing: Theme.gap

            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                visible: !memoryManager.supported
                hoverable: false
                Text {
                    anchors.fill: parent
                    verticalAlignment: Text.AlignVCenter
                    wrapMode: Text.WordWrap
                    text: "As métricas e a limpeza de memória só estão disponíveis no Windows."
                    color: Theme.warning
                    font.pixelSize: 12
                }
            }

            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 168
                hoverable: false
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 12
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                text: "Limpeza de RAM"
                                color: Theme.text
                                font.pixelSize: 18
                                font.weight: Font.DemiBold
                            }
                            Text {
                                text: memoryManager.lastCleanedLabel + (memoryManager.lastFreedText !== "" ? " · " + memoryManager.lastFreedText : "")
                                color: Theme.textDim
                                font.pixelSize: 12
                            }
                        }
                        GlassButton {
                            text: memoryManager.busy ? "A limpar…" : "Limpar"
                            primary: true
                            busy: memoryManager.busy
                            enabled: memoryManager.supported && !memoryManager.busy
                            onClicked: memoryManager.cleanRam()
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 10
                        radius: 5
                        color: Theme.chip
                        Rectangle {
                            width: parent.width * root.usedRatio
                            height: parent.height
                            radius: 5
                            color: Theme.accent
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Rectangle {
                            width: 8
                            height: 8
                            radius: 4
                            color: Theme.accent
                        }
                        Text {
                            text: "Usado " + root.gb(memoryManager.usedGb) + " GB"
                            color: Theme.text
                            font.pixelSize: 12
                        }
                        Rectangle {
                            width: 8
                            height: 8
                            radius: 4
                            color: Theme.success
                        }
                        Text {
                            text: "Livre " + root.gb(memoryManager.availGb) + " GB"
                            color: Theme.text
                            font.pixelSize: 12
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                        Text {
                            text: memoryManager.hasData ? memoryManager.totalGb.toFixed(0) + " GB total" : "— GB total"
                            color: Theme.textDim
                            font.pixelSize: 12
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.textDim
                        font.pixelSize: 11
                        text: "A limpeza pede ao Windows para aparar o working set de processos de utilizador elegíveis. Não fecha nem termina aplicações. Processos do sistema, serviços, anti-cheats, o VYTRIX e a lista de permissões ficam de fora."
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.gap

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 248
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 10
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "Rotina"
                                color: Theme.text
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            HelpTip {
                                text: "A rotina usa a mesma limpeza segura do botão Limpar. Nunca fecha aplicações."
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                            Text {
                                text: "Automatizar limpezas"
                                color: Theme.textDim
                                font.pixelSize: 12
                            }
                            GlassToggle {
                                status: memoryManager.autoCleanEnabled ? "on" : "off"
                                onToggleRequested: wanted => memoryManager.autoCleanEnabled = wanted
                            }
                        }
                        Text {
                            text: "Executar quando:"
                            color: Theme.textDim
                            font.pixelSize: 12
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 36
                            radius: Theme.radiusSm
                            color: memoryManager.autoCleanTrigger === "game" ? Theme.chip : "transparent"
                            border.width: 1
                            border.color: Theme.glassBorder
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                Rectangle {
                                    width: 14
                                    height: 14
                                    radius: 7
                                    border.width: 2
                                    border.color: memoryManager.autoCleanTrigger === "game" ? Theme.accent : Theme.textDim
                                    Rectangle {
                                        anchors.centerIn: parent
                                        width: 6
                                        height: 6
                                        radius: 3
                                        visible: memoryManager.autoCleanTrigger === "game"
                                        color: Theme.accent
                                    }
                                }
                                Text {
                                    text: "uma sessão de jogo começa"
                                    color: Theme.text
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                preventStealing: false
                                onClicked: memoryManager.autoCleanTrigger = "game"
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 36
                            radius: Theme.radiusSm
                            color: memoryManager.autoCleanTrigger === "threshold" ? Theme.chip : "transparent"
                            border.width: 1
                            border.color: Theme.glassBorder
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8
                                Rectangle {
                                    width: 14
                                    height: 14
                                    radius: 7
                                    border.width: 2
                                    border.color: memoryManager.autoCleanTrigger === "threshold" ? Theme.accent : Theme.textDim
                                    Rectangle {
                                        anchors.centerIn: parent
                                        width: 6
                                        height: 6
                                        radius: 3
                                        visible: memoryManager.autoCleanTrigger === "threshold"
                                        color: Theme.accent
                                    }
                                }
                                Text {
                                    text: "a utilização passa de 80%"
                                    color: Theme.text
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                }
                                Rectangle {
                                    Layout.preferredWidth: 148
                                    Layout.preferredHeight: 28
                                    radius: 6
                                    color: Theme.chip
                                    border.width: 1
                                    border.color: Theme.glassBorder
                                    Text {
                                        anchors.centerIn: parent
                                        text: memoryManager.autoCleanIntervalMinutes === 15 ? "A cada 15 min" : memoryManager.autoCleanIntervalMinutes === 30 ? "A cada 30 min" : memoryManager.autoCleanIntervalMinutes === 120 ? "A cada 2 horas" : "Uma vez por hora"
                                        color: Theme.text
                                        font.pixelSize: 11
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        preventStealing: false
                                        onClicked: {
                                            var m = memoryManager.autoCleanIntervalMinutes;
                                            memoryManager.autoCleanIntervalMinutes = m === 15 ? 30 : m === 30 ? 60 : m === 60 ? 120 : 15;
                                        }
                                    }
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                anchors.rightMargin: 156
                                preventStealing: false
                                onClicked: memoryManager.autoCleanTrigger = "threshold"
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            radius: Theme.radiusSm
                            color: Theme.chip
                            Text {
                                anchors.fill: parent
                                anchors.margins: 10
                                wrapMode: Text.WordWrap
                                color: Theme.textDim
                                font.pixelSize: 11
                                text: "A limpeza é rápida, mas o sistema pode ficar um pouco mais lento enquanto os working sets voltam a encher."
                            }
                        }
                    }
                }

                GlassCard {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 248
                    hoverable: false
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 10
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "Lista de permissões"
                                color: Theme.text
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            HelpTip {
                                text: "Aplicações nesta lista nunca têm o working set aparado. Indica o nome do executável, por exemplo Discord.exe."
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                            GlassButton {
                                text: "+ Adicionar"
                                onClicked: root.addingExclusion = true
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            visible: root.addingExclusion
                            InputBox {
                                id: exclusionField
                                Layout.fillWidth: true
                                placeholder: "Nome do executável ou caminho"
                                text: root.exclusionDraft
                                onEdited: root.exclusionDraft = text
                                onAccepted: {
                                    if (memoryManager.addExclusion(text)) {
                                        root.exclusionDraft = "";
                                        text = "";
                                        root.addingExclusion = false;
                                    }
                                }
                            }
                            GlassButton {
                                text: "Guardar"
                                primary: true
                                onClicked: {
                                    if (memoryManager.addExclusion(exclusionField.text)) {
                                        exclusionField.text = "";
                                        root.exclusionDraft = "";
                                        root.addingExclusion = false;
                                    }
                                }
                            }
                        }
                        Flickable {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            contentWidth: width
                            contentHeight: exclusionCol.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            interactive: true
                            flickableDirection: Flickable.VerticalFlick
                            Controls.ScrollBar.vertical: GlassScrollBar {}
                            visible: memoryManager.exclusions.length > 0
                            Column {
                                id: exclusionCol
                                width: parent.width
                                spacing: 6
                                Repeater {
                                    model: memoryManager.exclusions
                                    delegate: Rectangle {
                                        required property string modelData
                                        width: exclusionCol.width
                                        height: 32
                                        radius: Theme.radiusSm
                                        color: Theme.chip
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 10
                                            anchors.rightMargin: 6
                                            Text {
                                                Layout.fillWidth: true
                                                text: modelData
                                                color: Theme.text
                                                font.pixelSize: 12
                                                elide: Text.ElideRight
                                            }
                                            GlassButton {
                                                text: "Remover"
                                                onClicked: memoryManager.removeExclusion(modelData)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: memoryManager.exclusions.length === 0 && !root.addingExclusion
                            spacing: 6
                            Item {
                                Layout.fillHeight: true
                            }
                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: "Nenhuma exceção adicionada"
                                color: Theme.text
                                font.pixelSize: 13
                            }
                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                text: "Mantém as tuas aplicações essenciais intactas"
                                color: Theme.textDim
                                font.pixelSize: 12
                            }
                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: "Prefere não limpar um aplicativo específico? Adicionar aplicativo"
                                color: Theme.accent
                                font.pixelSize: 12
                                MouseArea {
                                    anchors.fill: parent
                                    preventStealing: false
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.addingExclusion = true
                                }
                            }
                            Item {
                                Layout.fillHeight: true
                            }
                        }
                    }
                }
            }

            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                visible: memoryManager.lastAction !== ""
                hoverable: false
                Text {
                    anchors.fill: parent
                    verticalAlignment: Text.AlignVCenter
                    wrapMode: Text.WordWrap
                    text: memoryManager.lastAction
                    color: Theme.text
                    font.pixelSize: 12
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Aplicações por memória"
                    color: Theme.text
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                HelpTip {
                    text: "Working Set = parte da memória de cada aplicação que está agora na RAM. Fechar continua a ser um pedido normal (WM_CLOSE), separado da limpeza."
                }
                Item {
                    Layout.fillWidth: true
                }
                Text {
                    text: "Só aplicações com janela"
                    color: Theme.textDim
                    font.pixelSize: 11
                }
                GlassToggle {
                    status: root.showAll ? "off" : "on"
                    onToggleRequested: w => root.showAll = !w
                }
                GlassButton {
                    text: "Analisar agora"
                    enabled: !memoryManager.busy
                    onClicked: memoryManager.refresh()
                }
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
                                    color: Theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.accessDenied ? "Acesso não permitido às métricas deste processo" : modelData.workingMb.toFixed(0) + " MB em RAM · " + modelData.privateMb.toFixed(0) + " MB privada · CPU " + modelData.cpuPct.toFixed(1) + " %"
                                    color: Theme.textDim
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }
                            RiskChip {
                                visible: modelData.isProtected
                                customText: "Protegido"
                                customColor: Theme.danger
                            }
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
                                text: "Vai ser pedido o fecho normal a " + modelData.name + ". O VYTRIX não força o fecho."
                            }
                            GlassButton {
                                text: "Confirmar fecho"
                                danger: true
                                onClicked: {
                                    var n = modelData.id;
                                    root.confirmName = "";
                                    memoryManager.closeGroup(n);
                                }
                            }
                            GlassButton {
                                text: "Cancelar"
                                onClicked: root.confirmName = ""
                            }
                        }
                    }
                }
            }

            GlassCard {
                Layout.fillWidth: true
                Layout.preferredHeight: 72
                hoverable: false
                RowLayout {
                    anchors.fill: parent
                    spacing: 12
                    ColumnLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "Temporários do VYTRIX"
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: Theme.textDim
                            font.pixelSize: 11
                            text: "Apaga apenas cache e ficheiros temporários do próprio VYTRIX."
                        }
                    }
                    GlassButton {
                        text: "Limpar temporários"
                        onClicked: memoryManager.cleanOwnTemp()
                    }
                }
            }
        }
    }
}
