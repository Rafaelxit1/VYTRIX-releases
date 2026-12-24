import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

// Biblioteca de jogos: grelha de capas. Clica num jogo para ver as opções; os jogos em execução aparecem marcados.
PageBase {
    id: root

    title: "Jogos"
    subtitle: gameAgent.runningCount > 0 ? gameAgent.runningCount + " em execução" : "Adiciona os teus jogos e o VYTRIX trata da prioridade enquanto jogas"

    property string selectedId: ""
    readonly property var selectedGame: {
        var g = gameAgent.games
        for (var i = 0; i < g.length; ++i) if (g[i].id === selectedId) return g[i]
        return null
    }

    // Cor da capa derivada do nome (estável entre execuções)
    function coverHue(name) {
        var h = 0
        for (var i = 0; i < name.length; ++i) h = (h * 31 + name.charCodeAt(i)) % 360
        return h / 360
    }

    headerActions: [
        GlassButton { text: "Atualizar"; icon: "\uE72C"; onClicked: gameAgent.refresh() },
        GlassButton { text: "Adicionar jogo"; icon: "\uE710"; primary: true; onClicked: gameAgent.addGameFromDialog() }
    ]

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        Banner {
            Layout.fillWidth: true
            visible: !gameAgent.stateReady
            kind: "error"
            title: "Não foi possível guardar o estado"
            text: gameAgent.stateError
        }

        // Opções globais, numa linha
        GlassCard {
            Layout.fillWidth: true
            Layout.preferredHeight: opts.implicitHeight + 2 * padding
            hoverable: false
            padding: Theme.sp4
            Flow {
                id: opts
                width: parent.width
                spacing: Theme.sp6
                Row {
                    spacing: Theme.sp3
                    GlassToggle { status: gameAgent.autoApply ? "on" : "off"; onToggleRequested: (w) => gameAgent.setAutoApply(w) }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: "Prioridade alta automática"; color: Theme.text; font.pixelSize: Theme.fsBody }
                    HelpTip { anchors.verticalCenter: parent.verticalCenter; text: "Aplica «Acima do normal» ao processo do jogo enquanto está aberto e repõe no fim. Não injeta código no jogo." }
                }
                Row {
                    spacing: Theme.sp3
                    GlassToggle { status: gameAgent.useGamePowerPlan ? "on" : "off"; onToggleRequested: (w) => gameAgent.setUseGamePowerPlan(w) }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: "Plano de energia de jogo"; color: Theme.text; font.pixelSize: Theme.fsBody }
                    HelpTip { anchors.verticalCenter: parent.verticalCenter; text: "Opcional. Pode aumentar consumo, temperatura e ruído. É reposto quando o jogo fecha." }
                }
            }
        }

        // Detalhe do jogo selecionado
        GlassCard {
            id: detail
            Layout.fillWidth: true
            Layout.preferredHeight: root.selectedGame ? detailCol.implicitHeight + 2 * padding : 0
            visible: root.selectedGame !== null
            hoverable: false
            padding: Theme.sp4
            clip: true
            Behavior on Layout.preferredHeight { NumberAnimation { duration: Theme.normal; easing.type: Theme.easeOut } }

            ColumnLayout {
                id: detailCol
                width: parent.width
                spacing: Theme.sp3
                RowLayout {
                    Layout.fillWidth: true
                    Text { Layout.fillWidth: true; text: root.selectedGame ? root.selectedGame.name : ""; color: Theme.text; font.pixelSize: Theme.fsHeading; font.weight: Font.DemiBold; elide: Text.ElideRight }
                    GlassButton { text: "Fechar"; onClicked: root.selectedId = "" }
                }
                Text { Layout.fillWidth: true; text: root.selectedGame ? root.selectedGame.imageName : ""; color: Theme.textDim; font.pixelSize: Theme.fsCaption + 1; elide: Text.ElideMiddle }
                Text {
                    Layout.fillWidth: true
                    visible: root.selectedGame && root.selectedGame.detected && root.selectedGame.note.length > 0
                    text: root.selectedGame ? root.selectedGame.note : ""
                    color: Theme.warning; font.pixelSize: Theme.fsBody - 1; wrapMode: Text.WordWrap
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.sp5
                    Row {
                        spacing: Theme.sp3
                        Text { anchors.verticalCenter: parent.verticalCenter; text: "Prioridade"; color: Theme.textDim; font.pixelSize: Theme.fsBody }
                        Segmented {
                            current: root.selectedGame ? root.selectedGame.priority : "normal"
                            options: [{ v: "normal", t: "Normal" }, { v: "above_normal", t: "Acima do normal" }]
                            onPicked: (v) => gameAgent.setGamePriority(root.selectedGame.id, v)
                        }
                    }
                    Row {
                        spacing: Theme.sp3
                        visible: root.selectedGame && root.selectedGame.custom && root.selectedGame.gpuPreferenceAvailable
                        Text { anchors.verticalCenter: parent.verticalCenter; text: "GPU de alto desempenho"; color: Theme.textDim; font.pixelSize: Theme.fsBody }
                        GlassToggle {
                            status: root.selectedGame && root.selectedGame.gpuPreferenceEnabled ? "on" : "off"
                            onToggleRequested: (w) => gameAgent.setGameGpuPreference(root.selectedGame.id, w)
                        }
                    }
                }
                Row {
                    spacing: Theme.sp2
                    GlassButton { visible: root.selectedGame && root.selectedGame.custom && !root.selectedGame.detected; text: "Iniciar"; icon: "\uE768"; primary: true; onClicked: gameAgent.launchGame(root.selectedGame.id) }
                    GlassButton { visible: root.selectedGame && root.selectedGame.custom && !root.selectedGame.detected; text: "Remover da biblioteca"; danger: true; onClicked: { var id = root.selectedGame.id; root.selectedId = ""; gameAgent.removeGame(id) } }
                }
            }
        }

        EmptyState {
            Layout.fillWidth: true
            Layout.topMargin: Theme.sp8
            visible: gameAgent.games.length === 0
            icon: "\uE7FC"
            title: "A biblioteca está vazia"
            text: "Adiciona o executável de um jogo para o veres aqui."
            GlassButton { text: "Adicionar jogo"; primary: true; onClicked: gameAgent.addGameFromDialog() }
        }

        // Grelha de capas
        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: gameAgent.games.length > 0
            clip: true
            contentWidth: width
            contentHeight: grid.childrenRect.height + 8
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: GlassScrollBar { }

            Flow {
                id: grid
                // Reparte a largura por colunas inteiras: capas sempre alinhadas à esquerda e com a mesma largura
                readonly property int minTile: 172
                readonly property int cols: Math.max(1, Math.floor((flick.width - 12 + spacing) / (minTile + spacing)))
                readonly property real tileW: Math.floor((flick.width - 12 - (cols - 1) * spacing) / cols)
                width: flick.width - 12
                spacing: Theme.sp4

                Repeater {
                    model: gameAgent.games
                    delegate: Item {
                        id: tile
                        required property var modelData
                        readonly property bool running: modelData.detected
                        readonly property bool selected: root.selectedId === modelData.id
                        width: grid.tileW
                        height: Math.round(grid.tileW * 1.4)

                        scale: tileHover.hovered ? 1.025 : 1.0
                        Behavior on scale { NumberAnimation { duration: Theme.fast; easing.type: Theme.easeOut } }

                        // Capa: gradiente estável gerado a partir do nome
                        Rectangle {
                            id: cover
                            anchors.fill: parent
                            radius: Theme.radiusMd
                            border.width: tile.selected ? 2 : 1
                            border.color: tile.selected ? Theme.accent : Theme.glassBorder
                            gradient: Gradient {
                                GradientStop { position: 0.0; color: Qt.hsla(root.coverHue(tile.modelData.name), 0.55, Theme.dark ? 0.32 : 0.62, 1) }
                                GradientStop { position: 1.0; color: Qt.hsla((root.coverHue(tile.modelData.name) + 0.12) % 1, 0.6, Theme.dark ? 0.14 : 0.42, 1) }
                            }
                            Text {
                                anchors.centerIn: parent
                                anchors.verticalCenterOffset: -tile.height * 0.08
                                text: tile.modelData.name.charAt(0).toUpperCase()
                                font.pixelSize: Math.round(tile.width * 0.42)
                                font.weight: Font.Black
                                color: Qt.rgba(1, 1, 1, 0.9)
                            }
                            // Nome em rodapé sobre película escura
                            Rectangle {
                                anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                                height: nameCol.implicitHeight + Theme.sp3 * 2
                                radius: Theme.radiusMd
                                color: Qt.rgba(0, 0, 0, 0.55)
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: parent.radius; color: parent.color }
                                Column {
                                    id: nameCol
                                    anchors.left: parent.left; anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: Theme.sp3
                                    spacing: 1
                                    Text { width: parent.width; text: tile.modelData.name; color: "white"; font.pixelSize: Theme.fsBody; font.weight: Font.DemiBold; elide: Text.ElideRight }
                                    Text { width: parent.width; text: tile.running ? "Em execução" : (tile.modelData.custom ? "Adicionado" : "Catálogo"); color: tile.running ? Theme.success : Qt.rgba(1, 1, 1, 0.65); font.pixelSize: Theme.fsCaption }
                                }
                            }
                            // Estado "em execução"
                            Rectangle {
                                visible: tile.running
                                x: Theme.sp3; y: Theme.sp3
                                width: 10; height: 10; radius: 5
                                color: Theme.success
                                border.width: 2; border.color: Qt.rgba(0, 0, 0, 0.4)
                            }
                        }

                        HoverHandler { id: tileHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: root.selectedId = (tile.selected ? "" : tile.modelData.id) }
                        Accessible.role: Accessible.Button
                        Accessible.name: tile.modelData.name
                    }
                }
            }
        }
    }
}
