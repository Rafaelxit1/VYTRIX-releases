import QtQuick
import QtQuick.Controls as Controls
import Vytrix.UI

Item {
    id: root

    property bool opened: false
    property string query: ""
    signal navigate(int pageIndex)
    signal actionRequested(string action)
    signal tweakRequested(string tweakId, string title)
    signal dismissed()

    function open() {
        query = ""
        opened = true
        Qt.callLater(searchField.forceActiveFocus)
    }

    function close() {
        opened = false
        query = ""
        dismissed()
    }

    function matches(text) {
        var q = query.trim().toLowerCase()
        return q.length === 0 || text.toLowerCase().indexOf(q) >= 0
    }

    visible: opened
    z: 300

    Rectangle {
        anchors.fill: parent
        color: Theme.overlayScrim
        opacity: root.opened ? 1 : 0
        MouseArea { anchors.fill: parent; onClicked: root.close() }
    }

    GlassCard {
        id: palette
        width: Math.min(parent.width - 48, 700)
        height: Math.min(parent.height - 70, 590)
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(28, (parent.height - height) * 0.22)
        padding: 18
        hoverable: false

        Column {
            anchors.fill: parent
            spacing: 12

            Row {
                width: parent.width
                spacing: 10
                Text {
                    text: "\uE721"
                    font.family: Theme.iconFont
                    font.pixelSize: 20
                    color: Theme.accent
                    anchors.verticalCenter: parent.verticalCenter
                }
                Column {
                    width: parent.width - 60
                    Text { text: "Pesquisar"; color: Theme.text; font.pixelSize: 16; font.weight: Font.DemiBold }
                    Text { text: "Secções, definições e tweaks"; color: Theme.textDim; font.pixelSize: 11 }
                }
                Text {
                    text: "ESC"
                    color: Theme.textDim
                    font.pixelSize: 11
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            Rectangle {
                width: parent.width
                height: 46
                radius: 13
                color: Theme.chip
                border.width: 1
                border.color: searchField.activeFocus ? Theme.accent : Theme.glassBorder
                TextInput {
                    id: searchField
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.text
                    selectedTextColor: Theme.text
                    selectionColor: Theme.accent
                    font.pixelSize: 14
                    selectByMouse: true
                    onTextChanged: root.query = text
                    onAccepted: {
                        for (var i = 0; i < commandModel.count; ++i) {
                            var row = commandModel.get(i)
                            if (root.matches(row.label + " " + row.detail)) {
                                if (row.action === "navigate") root.navigate(row.pageIndex)
                                else root.actionRequested(row.action)
                                root.close()
                                return
                            }
                        }
                    }
                    Text {
                        visible: searchField.text.length === 0 && !searchField.activeFocus
                        text: "Pesquisar uma página, definição ou tweak…"
                        color: Theme.textDim
                        font.pixelSize: 14
                    }
                }
            }

            Text { text: "Secções e ações"; color: Theme.textDim; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 1.2 }

            ListView {
                id: commandList
                width: parent.width
                height: 230
                clip: true
                spacing: 4
                interactive: true
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.VerticalFlick
                Controls.ScrollBar.vertical: GlassScrollBar { }
                model: commandModel
                delegate: Rectangle {
                    id: commandRow
                    required property string label
                    required property string detail
                    required property int pageIndex
                    required property string action
                    required property int index
                    readonly property bool matched: root.matches(label + " " + detail)
                        && (root.query.trim().length > 0 || index < 7)

                    width: ListView.view.width
                    height: matched ? 48 : 0
                    visible: matched
                    radius: 10
                    color: mouse.containsMouse ? Theme.chip : "transparent"
                    border.width: mouse.containsMouse ? 1 : 0
                    border.color: Theme.glassBorder

                    Row {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 12
                        Text {
                            width: 26
                            anchors.verticalCenter: parent.verticalCenter
                            text: commandRow.action === "navigate" ? "\uE8A5" : "\uE713"
                            font.family: Theme.iconFont
                            font.pixelSize: 15
                            color: Theme.accent
                        }
                        Column {
                            width: parent.width - 70
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2
                            Text { text: commandRow.label; color: Theme.text; font.pixelSize: 12; font.weight: Font.DemiBold; elide: Text.ElideRight; width: parent.width }
                            Text { text: commandRow.detail; color: Theme.textDim; font.pixelSize: 11; elide: Text.ElideRight; width: parent.width }
                        }
                        Text { text: "↵"; color: Theme.textDim; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter }
                    }
                    MouseArea {
                        id: mouse
                        anchors.fill: parent
                        hoverEnabled: true
                        preventStealing: false
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (commandRow.action === "navigate") root.navigate(commandRow.pageIndex)
                            else root.actionRequested(commandRow.action)
                            root.close()
                        }
                    }
                }
            }

            Text {
                visible: root.query.trim().length >= 2
                text: "Tweaks"
                color: Theme.textDim
                font.pixelSize: 11
                font.weight: Font.Bold
                font.letterSpacing: 1.2
            }

            ListView {
                id: tweakList
                width: parent.width
                height: root.query.trim().length >= 2 ? Math.min(contentHeight, 150) : 0
                clip: true
                spacing: 3
                interactive: true
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.VerticalFlick
                Controls.ScrollBar.vertical: GlassScrollBar { }
                model: tweaks
                delegate: Rectangle {
                    id: tweakRow
                    required property string tweakId
                    required property string title
                    required property string description
                    required property string category
                    required property string risk
                    required property string tweakState
                    readonly property bool matched: root.query.trim().length >= 2
                        && !(appSettings.safeMode && risk === "expert" && tweakState === "off")
                        && (title + " " + description + " " + category).toLowerCase().indexOf(root.query.trim().toLowerCase()) >= 0

                    width: ListView.view.width
                    height: matched ? 48 : 0
                    visible: matched
                    radius: 9
                    color: tweakMouse.containsMouse ? Theme.chip : "transparent"
                    Row {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10
                        Text { text: "\uE9D9"; font.family: Theme.iconFont; font.pixelSize: 14; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                        Column {
                            width: parent.width - 38
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2
                            Text { text: tweakRow.title; color: Theme.text; font.pixelSize: 11; font.weight: Font.DemiBold; elide: Text.ElideRight; width: parent.width }
                            Text { text: tweakRow.category; color: Theme.textDim; font.pixelSize: 11; elide: Text.ElideRight; width: parent.width }
                        }
                    }
                    MouseArea {
                        id: tweakMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        preventStealing: false
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.tweakRequested(tweakRow.tweakId, tweakRow.title)
                            root.close()
                        }
                    }
                }
            }

            Text {
                visible: root.query.trim().length > 0 && commandList.contentHeight === 0 && tweakList.contentHeight === 0
                text: "Não foram encontrados resultados."
                color: Theme.textDim
                font.pixelSize: 12
            }

            Row {
                width: parent.width
                spacing: 8
                Text { text: "Ctrl"; color: Theme.textDim; font.pixelSize: 11 }
                Text { text: "+"; color: Theme.textDim; font.pixelSize: 11 }
                Text { text: "K"; color: Theme.textDim; font.pixelSize: 11; font.weight: Font.Bold }
                Item { width: 1; height: 1 }

            }
        }
    }

    ListModel {
        id: commandModel
        ListElement { label: "Início"; detail: "Estado do PC"; pageIndex: 0; action: "navigate" }
        ListElement { label: "Internet › Rede"; detail: "Ping, jitter e adaptadores"; pageIndex: 10; action: "navigate" }
        ListElement { label: "Internet › DNS"; detail: "DNS e DNS over HTTPS"; pageIndex: 11; action: "navigate" }
        ListElement { label: "Internet › Conexões"; detail: "Perfis de jogos e análise da rota"; pageIndex: 12; action: "navigate" }
        ListElement { label: "Internet › Rota de jogos"; detail: "Rota direta e interface local"; pageIndex: 13; action: "navigate" }
        ListElement { label: "Tweaks"; detail: "Otimizações reversíveis"; pageIndex: 20; action: "navigate" }
        ListElement { label: "Jogos"; detail: "Biblioteca e prioridade por jogo"; pageIndex: 30; action: "navigate" }
        ListElement { label: "Sistema › Sistema"; detail: "Serviços, energia e tarefas"; pageIndex: 40; action: "navigate" }
        ListElement { label: "Sistema › Memória"; detail: "RAM e aplicações abertas"; pageIndex: 41; action: "navigate" }
        ListElement { label: "Manutenção"; detail: "Limpeza, arranque e restauro"; pageIndex: 50; action: "navigate" }
        ListElement { label: "Definições"; detail: "Aparência, desempenho e segurança"; pageIndex: 60; action: "navigate" }
        ListElement { label: "Painel durante o jogo"; detail: "Mostrar ou ocultar o painel por cima do jogo"; pageIndex: -1; action: "overlay" }
        ListElement { label: "Tema escuro"; detail: "Ativar o tema escuro"; pageIndex: -1; action: "dark" }
        ListElement { label: "Tema claro"; detail: "Ativar o tema claro"; pageIndex: -1; action: "light" }
        ListElement { label: "VYTRIX leve"; detail: "Reduzir efeitos e animações"; pageIndex: -1; action: "lite" }
        ListElement { label: "Movimento reduzido"; detail: "Reduzir as animações"; pageIndex: -1; action: "reducedMotion" }
    }

    Shortcut { sequence: "Escape"; enabled: root.opened; onActivated: root.close() }
    MouseArea { anchors.fill: parent; enabled: false; visible: false }
}
