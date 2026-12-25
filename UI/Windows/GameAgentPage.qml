import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

// Biblioteca de jogos instalados: capas, favoritos e ecrã de detalhe.
PageBase {
    id: root

    title: root.selectedGame ? root.selectedGame.name : "Jogos"
    subtitle: root.selectedGame ? (root.selectedGame.launcherLabel || "Biblioteca") : (gameAgent.runningCount > 0 ? gameAgent.runningCount + " em execução" : "Jogos instalados no Steam, Epic, Riot e adicionados por ti")

    property string selectedId: ""
    property bool favoritesOnly: false
    readonly property var selectedGame: {
        var g = gameAgent.games;
        for (var i = 0; i < g.length; ++i)
            if (g[i].id === selectedId)
                return g[i];
        return null;
    }
    readonly property var favoriteGames: {
        var out = [];
        var g = gameAgent.games;
        for (var i = 0; i < g.length; ++i)
            if (appSettings.isFavoriteGame(g[i].id))
                out.push(g[i]);
        return out;
    }
    readonly property var visibleGames: root.favoritesOnly ? root.favoriteGames : gameAgent.games

    headerActions: [
        GlassButton {
            visible: root.selectedGame === null
            text: "Atualizar"
            icon: "\uE72C"
            onClicked: gameAgent.rescanLibrary()
        },
        GlassButton {
            visible: root.selectedGame === null
            text: "Adicionar jogo"
            icon: "\uE710"
            primary: true
            onClicked: gameAgent.addGameFromDialog()
        }
    ]

    Item {
        anchors.fill: parent
        clip: true

        // Biblioteca
        ColumnLayout {
            id: library
            anchors.fill: parent
            spacing: Theme.gap
            opacity: root.selectedGame ? 0 : 1
            visible: opacity > 0
            enabled: root.selectedGame === null
            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.normal
                    easing.type: Theme.easeOut
                }
            }

            Banner {
                Layout.fillWidth: true
                visible: !gameAgent.stateReady
                kind: "error"
                title: "Não foi possível guardar o estado"
                text: gameAgent.stateError
            }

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
                        GlassToggle {
                            status: gameAgent.autoApply ? "on" : "off"
                            onToggleRequested: w => gameAgent.setAutoApply(w)
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Prioridade alta automática"
                            color: Theme.text
                            font.pixelSize: Theme.fsBody
                        }
                        HelpTip {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Aplica «Acima do normal» ao processo do jogo enquanto está aberto e repõe no fim. Não injeta código no jogo."
                        }
                    }
                    Row {
                        spacing: Theme.sp3
                        GlassToggle {
                            status: gameAgent.useGamePowerPlan ? "on" : "off"
                            onToggleRequested: w => gameAgent.setUseGamePowerPlan(w)
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Plano de energia de jogo"
                            color: Theme.text
                            font.pixelSize: Theme.fsBody
                        }
                        HelpTip {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Opcional. Pode aumentar consumo, temperatura e ruído. É reposto quando o jogo fecha."
                        }
                    }
                    Row {
                        spacing: Theme.sp3
                        GlassToggle {
                            status: root.favoritesOnly ? "on" : "off"
                            onToggleRequested: w => root.favoritesOnly = w
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Favoritos"
                            color: Theme.text
                            font.pixelSize: Theme.fsBody
                        }
                    }
                }
            }

            EmptyState {
                Layout.fillWidth: true
                Layout.topMargin: Theme.sp8
                visible: root.visibleGames.length === 0
                icon: "\uE7FC"
                title: root.favoritesOnly ? "Ainda não há favoritos" : "A biblioteca está vazia"
                text: root.favoritesOnly ? "Marca a estrela numa capa para a fixares aqui." : "Instala um jogo no Steam, Epic ou Riot, ou adiciona um executável."
                GlassButton {
                    visible: !root.favoritesOnly
                    text: "Adicionar jogo"
                    primary: true
                    onClicked: gameAgent.addGameFromDialog()
                }
            }

            Flickable {
                id: flick
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.visibleGames.length > 0
                clip: true
                contentWidth: width
                contentHeight: libraryCol.childrenRect.height + 8
                boundsBehavior: Flickable.StopAtBounds
                interactive: true
                flickableDirection: Flickable.VerticalFlick
                Controls.ScrollBar.vertical: GlassScrollBar {}

                Column {
                    id: libraryCol
                    width: flick.width - 12
                    spacing: Theme.sp5

                    Column {
                        width: parent.width
                        spacing: Theme.sp3
                        visible: !root.favoritesOnly && root.favoriteGames.length > 0
                        Text {
                            text: "Favoritos"
                            color: Theme.text
                            font.pixelSize: Theme.fsSection
                            font.weight: Font.DemiBold
                        }
                        Flow {
                            id: favGrid
                            width: parent.width
                            spacing: Theme.sp4
                            readonly property int minTile: 148
                            readonly property int cols: Math.max(1, Math.floor((width + spacing) / (minTile + spacing)))
                            readonly property real tileW: Math.floor((width - (cols - 1) * spacing) / cols)
                            Repeater {
                                model: root.favoriteGames
                                delegate: GameCover {
                                    required property var modelData
                                    width: favGrid.tileW
                                    height: Math.round(favGrid.tileW * 1.4)
                                    title: modelData.name
                                    coverUrl: modelData.coverUrl || ""
                                    running: modelData.detected
                                    favorite: true
                                    onActivated: root.selectedId = modelData.id
                                    onFavoriteToggled: appSettings.toggleFavoriteGame(modelData.id)
                                }
                            }
                        }
                    }

                    Column {
                        width: parent.width
                        spacing: Theme.sp3
                        Text {
                            text: root.favoritesOnly ? "Favoritos" : "Biblioteca"
                            color: Theme.text
                            font.pixelSize: Theme.fsSection
                            font.weight: Font.DemiBold
                        }
                        Flow {
                            id: grid
                            width: parent.width
                            spacing: Theme.sp4
                            readonly property int minTile: 148
                            readonly property int cols: Math.max(1, Math.floor((width + spacing) / (minTile + spacing)))
                            readonly property real tileW: Math.floor((width - (cols - 1) * spacing) / cols)
                            Repeater {
                                model: root.visibleGames
                                delegate: GameCover {
                                    required property var modelData
                                    width: grid.tileW
                                    height: Math.round(grid.tileW * 1.4)
                                    title: modelData.name
                                    coverUrl: modelData.coverUrl || ""
                                    running: modelData.detected
                                    favorite: appSettings.isFavoriteGame(modelData.id)
                                    onActivated: root.selectedId = modelData.id
                                    onFavoriteToggled: appSettings.toggleFavoriteGame(modelData.id)
                                }
                            }
                        }
                    }
                }
            }
        }

        // Ecrã de detalhe
        Item {
            id: detail
            anchors.fill: parent
            x: root.selectedGame ? 0 : width * 0.08
            opacity: root.selectedGame ? 1 : 0
            visible: opacity > 0
            Behavior on x {
                NumberAnimation {
                    duration: Theme.normal
                    easing.type: Theme.easeOut
                }
            }
            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.normal
                    easing.type: Theme.easeOut
                }
            }

            Flickable {
                anchors.fill: parent
                clip: true
                contentWidth: width
                contentHeight: detailCol.implicitHeight + 8
                boundsBehavior: Flickable.StopAtBounds
                interactive: true
                flickableDirection: Flickable.VerticalFlick
                Controls.ScrollBar.vertical: GlassScrollBar {}

                ColumnLayout {
                    id: detailCol
                    width: parent.width
                    spacing: Theme.gap

                    RowLayout {
                        Layout.fillWidth: true
                        GlassButton {
                            text: "Voltar"
                            icon: "\uE72B"
                            onClicked: root.selectedId = ""
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                        GlassButton {
                            text: appSettings.isFavoriteGame(root.selectedId) ? "Remover dos favoritos" : "Adicionar aos favoritos"
                            onClicked: appSettings.toggleFavoriteGame(root.selectedId)
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap

                        GameCover {
                            Layout.preferredWidth: 220
                            Layout.preferredHeight: 308
                            title: root.selectedGame ? root.selectedGame.name : ""
                            coverUrl: root.selectedGame ? (root.selectedGame.coverUrl || "") : ""
                            running: root.selectedGame ? root.selectedGame.detected : false
                            favorite: appSettings.isFavoriteGame(root.selectedId)
                            onFavoriteToggled: appSettings.toggleFavoriteGame(root.selectedId)
                        }

                        GlassCard {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 308
                            hoverable: false
                            padding: Theme.sp5

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: Theme.sp4

                                Text {
                                    Layout.fillWidth: true
                                    text: root.selectedGame ? root.selectedGame.name : ""
                                    color: Theme.text
                                    font.pixelSize: Theme.fsHeading
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.WordWrap
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: root.selectedGame ? (root.selectedGame.launcherLabel || "") : ""
                                    color: Theme.textDim
                                    font.pixelSize: Theme.fsBody
                                }
                                Text {
                                    Layout.fillWidth: true
                                    visible: root.selectedGame && root.selectedGame.imageName
                                    text: root.selectedGame ? root.selectedGame.imageName : ""
                                    color: Theme.textDim
                                    font.pixelSize: Theme.fsCaption + 1
                                    elide: Text.ElideMiddle
                                }
                                Text {
                                    Layout.fillWidth: true
                                    visible: root.selectedGame && root.selectedGame.detected && root.selectedGame.note && root.selectedGame.note.length > 0
                                    text: root.selectedGame ? root.selectedGame.note : ""
                                    color: Theme.warning
                                    font.pixelSize: Theme.fsBody - 1
                                    wrapMode: Text.WordWrap
                                }

                                Row {
                                    spacing: Theme.sp3
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: "Prioridade"
                                        color: Theme.textDim
                                        font.pixelSize: Theme.fsBody
                                    }
                                    Segmented {
                                        current: root.selectedGame ? root.selectedGame.priority : "normal"
                                        options: [
                                            {
                                                v: "normal",
                                                t: "Normal"
                                            },
                                            {
                                                v: "above_normal",
                                                t: "Acima do normal"
                                            }
                                        ]
                                        onPicked: v => gameAgent.setGamePriority(root.selectedGame.id, v)
                                    }
                                }

                                Row {
                                    spacing: Theme.sp3
                                    visible: root.selectedGame && root.selectedGame.custom && root.selectedGame.gpuPreferenceAvailable
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: "GPU de alto desempenho"
                                        color: Theme.textDim
                                        font.pixelSize: Theme.fsBody
                                    }
                                    GlassToggle {
                                        status: root.selectedGame && root.selectedGame.gpuPreferenceEnabled ? "on" : "off"
                                        onToggleRequested: w => gameAgent.setGameGpuPreference(root.selectedGame.id, w)
                                    }
                                }

                                Item {
                                    Layout.fillHeight: true
                                }

                                Row {
                                    spacing: Theme.sp2
                                    GlassButton {
                                        text: "Entrar no jogo"
                                        icon: "\uE768"
                                        primary: true
                                        enabled: root.selectedGame && root.selectedGame.launchable && !root.selectedGame.detected
                                        onClicked: gameAgent.launchGame(root.selectedGame.id)
                                    }
                                    GlassButton {
                                        visible: root.selectedGame && root.selectedGame.custom
                                        text: "Remover da biblioteca"
                                        danger: true
                                        onClicked: {
                                            var id = root.selectedGame.id;
                                            root.selectedId = "";
                                            gameAgent.removeGame(id);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
