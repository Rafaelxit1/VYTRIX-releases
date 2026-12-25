import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

// Settings V2: navegação por secções, pesquisa, pré-visualização ao vivo do tema.
PageBase {
    id: root

    title: "Definições"
    subtitle: "Tudo aplica em direto. Cada opção pode ser reposta."

    readonly property var sections: ["Geral", "Aparência", "Desempenho", "Segurança", "Notificações", "Avançado", "Sobre"]
    property int current: 1
    property string query: ""

    // Sem pesquisa: só a secção atual. Com pesquisa: todas as linhas que combinam.
    function rowVisible(sec, text) {
        var q = query.trim().toLowerCase();
        if (q === "")
            return current === sec;
        return text.toLowerCase().indexOf(q) >= 0;
    }

    component SRow: SettingRow {
        property int sec: 0
        width: parent ? parent.width : 400
        visible: root.rowVisible(sec, label + " " + hint)
    }

    component SSection: Column {
        property int sec: 0
        property string name: ""
        width: parent ? parent.width : 400
        // com pesquisa, a secção só aparece se tiver linhas visíveis (o cabeçalho conta como 1)
        visible: root.query.trim() === "" ? root.current === sec : visibleChildren.length > 1
        spacing: 0

        Text {
            text: name
            font.pixelSize: 20
            font.weight: Font.DemiBold
            color: Theme.text
            bottomPadding: 10
            visible: true
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        // Pesquisa
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            radius: 21
            color: Theme.chip
            border.width: 1
            border.color: search.activeFocus ? Theme.accent : Theme.glassBorder

            Text {
                id: lens
                anchors.left: parent.left
                anchors.leftMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                text: "\uE721"
                font.family: Theme.iconFont
                font.pixelSize: 15
                color: Theme.textDim
            }
            TextInput {
                id: search
                anchors.left: lens.right
                anchors.leftMargin: 10
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.text
                font.pixelSize: 14
                clip: true
                selectByMouse: true
                onTextChanged: root.query = text

                Text {
                    visible: search.text === "" && !search.activeFocus
                    text: "Pesquisar definições…"
                    color: Theme.textDim
                    font.pixelSize: 14
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 16

            // Navegação
            GlassCard {
                Layout.preferredWidth: 200
                Layout.fillHeight: true
                hoverable: false
                padding: 12
                opacity: root.query.trim() === "" ? 1 : 0.5

                Column {
                    anchors.fill: parent
                    spacing: 4
                    Repeater {
                        model: root.sections
                        delegate: Rectangle {
                            id: nav
                            required property int index
                            required property string modelData
                            readonly property bool active: index === root.current

                            width: parent.width
                            height: 40
                            radius: 12
                            color: active ? Theme.soft(Theme.accent, 0.28) : (navHover.hovered ? Theme.chip : "transparent")
                            border.width: active ? 1 : 0
                            border.color: Theme.soft(Theme.accent, 0.7)
                            Behavior on color {
                                ColorAnimation {
                                    duration: Theme.fast
                                }
                            }

                            Text {
                                anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                text: nav.modelData
                                font.pixelSize: 14
                                font.weight: nav.active ? Font.DemiBold : Font.Normal
                                color: nav.active ? Theme.text : Theme.textDim
                            }
                            HoverHandler {
                                id: navHover
                                cursorShape: Qt.PointingHandCursor
                            }
                            MouseArea {
                                anchors.fill: parent
                                preventStealing: false
                                onClicked: {
                                    search.text = "";
                                    root.current = nav.index;
                                }
                            }
                        }
                    }
                }
            }

            // Conteúdo
            GlassCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                hoverable: false

                Flickable {
                    id: flick
                    anchors.fill: parent
                    contentWidth: width
                    contentHeight: body.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    interactive: true
                    flickableDirection: Flickable.VerticalFlick
                    Controls.ScrollBar.vertical: GlassScrollBar {}

                    Column {
                        id: body
                        width: flick.width - 12
                        spacing: 22

                        // ===== Geral =====
                        SSection {
                            sec: 0
                            name: "Geral"
                            SRow {
                                sec: 0
                                label: "Iniciar com o Windows"
                                hint: "Arranca o VYTRIX ao iniciar sessão (sem pedir administrador)."
                                GlassToggle {
                                    status: appSettings.startWithWindows ? "on" : "off"
                                    onToggleRequested: w => appSettings.startWithWindows = w
                                }
                            }
                            SRow {
                                sec: 0
                                label: "Iniciar minimizado na bandeja"
                                hint: "Quando inicia com o Windows, fica nos ícones ocultos em vez de abrir a janela."
                                GlassToggle {
                                    status: appSettings.startMinimized ? "on" : "off"
                                    onToggleRequested: w => appSettings.startMinimized = w
                                }
                            }
                            SRow {
                                sec: 0
                                label: "Minimizar para a bandeja ao fechar"
                                hint: "Ligado: o X esconde o VYTRIX nos ícones ocultos. Desligado: o X fecha por completo."
                                GlassToggle {
                                    status: appSettings.closeToTray ? "on" : "off"
                                    onToggleRequested: w => appSettings.closeToTray = w
                                }
                            }
                            SRow {
                                sec: 0
                                label: "Animação de abertura"
                                hint: "Mostra o logótipo animado ao abrir o VYTRIX."
                                GlassToggle {
                                    status: appSettings.introAnimation ? "on" : "off"
                                    onToggleRequested: w => appSettings.introAnimation = w
                                }
                            }
                        }

                        // ===== Aparência =====
                        SSection {
                            sec: 1
                            name: "Aparência"

                            // Pré-visualização ao vivo (usa as mesmas cores do tema)
                            Item {
                                width: parent.width
                                height: root.query.trim() === "" ? 190 : 0
                                visible: root.query.trim() === "" && root.current === 1

                                Rectangle {
                                    id: prev
                                    anchors.centerIn: parent
                                    width: Math.min(parent.width, 460)
                                    height: 170
                                    radius: Theme.radius
                                    color: Theme.bg
                                    border.width: 1
                                    border.color: Theme.glassBorder
                                    clip: true

                                    Rectangle {
                                        x: -40
                                        y: -40
                                        width: 170
                                        height: 170
                                        radius: 85
                                        color: Theme.accent
                                        opacity: 0.35
                                    }
                                    Rectangle {
                                        x: prev.width - 120
                                        y: prev.height - 90
                                        width: 170
                                        height: 170
                                        radius: 85
                                        color: "#00c2a8"
                                        opacity: 0.25
                                    }

                                    // barra lateral
                                    Rectangle {
                                        x: 10
                                        y: 10
                                        width: 64
                                        height: parent.height - 20
                                        radius: Math.min(Theme.radius, 14)
                                        color: Theme.glassFill
                                        border.width: 1
                                        border.color: Theme.glassBorder
                                        Column {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            y: 12
                                            spacing: 8
                                            Rectangle {
                                                width: 36
                                                height: 8
                                                radius: 4
                                                color: Theme.accent
                                            }
                                            Rectangle {
                                                width: 36
                                                height: 8
                                                radius: 4
                                                color: Theme.chip
                                            }
                                            Rectangle {
                                                width: 36
                                                height: 8
                                                radius: 4
                                                color: Theme.chip
                                            }
                                            Rectangle {
                                                width: 36
                                                height: 8
                                                radius: 4
                                                color: Theme.chip
                                            }
                                        }
                                    }
                                    // cartões
                                    Rectangle {
                                        x: 86
                                        y: 10
                                        width: parent.width - 96
                                        height: 70
                                        radius: Math.min(Theme.radius, 14)
                                        color: Theme.glassFill
                                        border.width: 1
                                        border.color: Theme.glassBorder
                                        Text {
                                            x: 14
                                            y: 12
                                            text: "Game DVR desligado"
                                            font.pixelSize: 13
                                            font.weight: Font.DemiBold
                                            color: Theme.text
                                        }
                                        Text {
                                            x: 14
                                            y: 34
                                            text: "Menos trabalho em segundo plano"
                                            font.pixelSize: 11
                                            color: Theme.textDim
                                        }
                                        Rectangle {
                                            x: parent.width - 56
                                            y: 22
                                            width: 40
                                            height: 22
                                            radius: 11
                                            color: Theme.success
                                            Rectangle {
                                                x: 20
                                                y: 2
                                                width: 18
                                                height: 18
                                                radius: 9
                                                color: "white"
                                            }
                                        }
                                    }
                                    Rectangle {
                                        x: 86
                                        y: 90
                                        width: parent.width - 96
                                        height: 70
                                        radius: Math.min(Theme.radius, 14)
                                        color: Theme.glassFill
                                        border.width: 1
                                        border.color: Theme.glassBorder
                                        Rectangle {
                                            x: 14
                                            y: 16
                                            width: 90
                                            height: 10
                                            radius: 5
                                            color: Theme.accent
                                        }
                                        Rectangle {
                                            x: 14
                                            y: 36
                                            width: parent.width - 28
                                            height: 8
                                            radius: 4
                                            color: Theme.chip
                                        }
                                        Rectangle {
                                            x: 14
                                            y: 50
                                            width: (parent.width - 28) * 0.6
                                            height: 8
                                            radius: 4
                                            color: Theme.chip
                                        }
                                    }
                                }
                            }

                            SRow {
                                sec: 1
                                label: "Tema escuro"
                                hint: "Desliga para usar o tema claro."
                                GlassToggle {
                                    status: appSettings.darkMode ? "on" : "off"
                                    onToggleRequested: w => appSettings.darkMode = w
                                }
                            }

                            SRow {
                                sec: 1
                                label: "Cor de destaque"
                                hint: "Botões, seleção e brilhos. O padrão é o roxo do logótipo."
                                height: Math.max(Theme.rowHeight, 84)
                                Column {
                                    spacing: 8
                                    Row {
                                        spacing: 8
                                        Repeater {
                                            model: ["#8a3dff", "#4da3ff", "#00c2a8", "#3ddc84", "#ffb454", "#ff5c6c", "#ff5cc8"]
                                            delegate: Rectangle {
                                                id: sw
                                                required property string modelData
                                                width: 26
                                                height: 26
                                                radius: 13
                                                color: modelData
                                                border.width: appSettings.accentColor === modelData ? 3 : 1
                                                border.color: appSettings.accentColor === modelData ? "white" : Theme.glassBorder
                                                MouseArea {
                                                    anchors.fill: parent
                                                    preventStealing: false
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: appSettings.accentColor = sw.modelData
                                                }
                                            }
                                        }
                                    }
                                    Rectangle {
                                        width: 130
                                        height: 30
                                        radius: 15
                                        color: Theme.chip
                                        border.width: 1
                                        border.color: hex.activeFocus ? Theme.accent : Theme.glassBorder
                                        TextInput {
                                            id: hex
                                            anchors.fill: parent
                                            anchors.leftMargin: 12
                                            anchors.rightMargin: 12
                                            verticalAlignment: TextInput.AlignVCenter
                                            text: appSettings.accentColor
                                            color: Theme.text
                                            font.pixelSize: 12
                                            font.family: "Consolas"
                                            maximumLength: 9
                                            selectByMouse: true
                                            onEditingFinished: appSettings.accentColor = text
                                        }
                                    }
                                }
                            }

                            SRow {
                                sec: 1
                                label: "Fundo"
                                hint: "Luzes de cor desfocadas por trás do vidro."
                                Segmented {
                                    current: appSettings.background
                                    options: [
                                        {
                                            v: "orbs",
                                            t: "Orbes"
                                        },
                                        {
                                            v: "aurora",
                                            t: "Aurora"
                                        },
                                        {
                                            v: "solid",
                                            t: "Sólido"
                                        }
                                    ]
                                    onPicked: v => appSettings.background = v
                                }
                            }
                            SRow {
                                sec: 1
                                label: "Transparência do vidro"
                                hint: "Intensidade do enchimento dos cartões."
                                GlassSlider {
                                    width: 220
                                    value: appSettings.glassOpacity
                                    onMoved: v => appSettings.glassOpacity = v
                                }
                            }
                            SRow {
                                sec: 1
                                label: "Desfoque do fundo"
                                hint: "Quanto as luzes de fundo se espalham atrás do vidro."
                                GlassSlider {
                                    width: 220
                                    value: appSettings.glassBlur
                                    onMoved: v => appSettings.glassBlur = v
                                }
                            }
                            SRow {
                                sec: 1
                                label: "Liquid Glass"
                                hint: "Vidro subtil e legível. No Windows 11 usa Acrylic; se não estiver disponível, os cartões mantêm o enchimento translúcido."
                                GlassToggle {
                                    status: appSettings.acrylic ? "on" : "off"
                                    onToggleRequested: w => appSettings.acrylic = w
                                }
                            }
                            SRow {
                                sec: 1
                                label: "Fundo ambiente"
                                hint: "Orbes suaves e um brilho que segue o rato. Pausa sozinho durante um jogo, com a janela minimizada ou no modo leve."
                                GlassToggle {
                                    status: appSettings.ambientBackground ? "on" : "off"
                                    onToggleRequested: w => appSettings.ambientBackground = w
                                }
                            }
                            SRow {
                                sec: 1
                                label: "Movimento"
                                hint: "Reduzido encurta as animações; Nenhum desliga-as."
                                Segmented {
                                    current: appSettings.motion
                                    options: [
                                        {
                                            v: "full",
                                            t: "Completo"
                                        },
                                        {
                                            v: "reduced",
                                            t: "Reduzido"
                                        },
                                        {
                                            v: "none",
                                            t: "Nenhum"
                                        }
                                    ]
                                    onPicked: v => appSettings.motion = v
                                }
                            }
                            SRow {
                                sec: 1
                                label: "Cantos"
                                hint: "Arredondamento dos cartões e botões."
                                Segmented {
                                    current: appSettings.corners
                                    options: [
                                        {
                                            v: "soft",
                                            t: "Suave"
                                        },
                                        {
                                            v: "normal",
                                            t: "Normal"
                                        },
                                        {
                                            v: "sharp",
                                            t: "Reto"
                                        }
                                    ]
                                    onPicked: v => appSettings.corners = v
                                }
                            }
                            SRow {
                                sec: 1
                                label: "Densidade"
                                hint: "Compacta mostra mais linhas no mesmo espaço."
                                Segmented {
                                    current: appSettings.density
                                    options: [
                                        {
                                            v: "comfortable",
                                            t: "Confortável"
                                        },
                                        {
                                            v: "compact",
                                            t: "Compacta"
                                        }
                                    ]
                                    onPicked: v => appSettings.density = v
                                }
                            }
                            SRow {
                                sec: 1
                                label: "Repor aparência"
                                hint: "Volta às cores e ao vidro originais."
                                GlassButton {
                                    text: "Repor"
                                    onClicked: appSettings.resetAppearance()
                                }
                            }
                        }

                        // ===== Desempenho =====
                        SSection {
                            sec: 2
                            name: "Desempenho"
                            SRow {
                                sec: 2
                                label: "VYTRIX leve"
                                hint: "Sem desfoque, sem animações e fundo sólido. Reduz o trabalho gráfico da interface."
                                GlassToggle {
                                    status: appSettings.liteMode ? "on" : "off"
                                    onToggleRequested: w => appSettings.liteMode = w
                                }
                            }
                            SRow {
                                sec: 2
                                label: "Overlay in-game"
                                hint: "Janela independente sempre no topo, sem injetar código no jogo. Funciona melhor em janela sem margens; FPS representa a última prova e não uma leitura em direto."
                                GlassToggle {
                                    status: appSettings.gameOverlayEnabled ? "on" : "off"
                                    onToggleRequested: w => appSettings.gameOverlayEnabled = w
                                }
                            }
                        }

                        // ===== Segurança =====
                        SSection {
                            sec: 3
                            name: "Segurança"
                            SRow {
                                sec: 3
                                label: "Modo seguro"
                                hint: "Esconde e bloqueia os tweaks Expert (os que reduzem a segurança). Os já ativos continuam visíveis para os reverteres."
                                GlassToggle {
                                    status: appSettings.safeMode ? "on" : "off"
                                    onToggleRequested: w => appSettings.safeMode = w
                                }
                            }
                            SRow {
                                sec: 3
                                label: "Confirmar tweaks de risco médio"
                                hint: "Pede confirmação antes de ativar um tweak 🟡. Os Expert pedem sempre."
                                GlassToggle {
                                    status: appSettings.confirmRisky ? "on" : "off"
                                    onToggleRequested: w => appSettings.confirmRisky = w
                                }
                            }
                            SRow {
                                sec: 3
                                label: "Administrador"
                                hint: core.isAdmin ? "O VYTRIX está a correr como administrador." : "Sem administrador. Os tweaks do sistema pedem permissão (UAC) só quando precisas."
                                GlassButton {
                                    visible: !core.isAdmin
                                    text: "Reiniciar como administrador"
                                    primary: true
                                    onClicked: core.restartAsAdmin()
                                }
                            }
                            SRow {
                                sec: 3
                                label: "Restauro"
                                hint: "Cada alteração guarda o valor original. Usa o Restore Center para reverter uma a uma ou tudo."
                            }
                        }

                        // ===== Notificações =====
                        SSection {
                            sec: 4
                            name: "Notificações"
                            SRow {
                                sec: 4
                                label: "Só erros e avisos"
                                hint: "Esconde as mensagens de sucesso."
                                GlassToggle {
                                    status: appSettings.onlyErrors ? "on" : "off"
                                    onToggleRequested: w => appSettings.onlyErrors = w
                                }
                            }
                            SRow {
                                sec: 4
                                label: "Duração"
                                hint: "Tempo que cada notificação fica no ecrã."
                                Segmented {
                                    current: String(appSettings.toastSeconds)
                                    options: [
                                        {
                                            v: "3",
                                            t: "3 s"
                                        },
                                        {
                                            v: "5",
                                            t: "5 s"
                                        },
                                        {
                                            v: "8",
                                            t: "8 s"
                                        },
                                        {
                                            v: "12",
                                            t: "12 s"
                                        }
                                    ]
                                    onPicked: v => appSettings.toastSeconds = parseInt(v)
                                }
                            }
                        }

                        // ===== Avançado =====
                        SSection {
                            sec: 5
                            name: "Avançado"
                            SRow {
                                sec: 5
                                label: "Pasta de dados"
                                hint: appSettings.dataFolder
                                GlassButton {
                                    text: "Abrir"
                                    onClicked: appSettings.openDataFolder()
                                }
                            }
                            SRow {
                                sec: 5
                                label: "Ficheiro de registo (log)"
                                hint: "Útil se algo correr mal: envia-me este ficheiro."
                                GlassButton {
                                    text: "Abrir"
                                    onClicked: appSettings.openLogFile()
                                }
                            }
                        }

                        // ===== Sobre =====
                        SSection {
                            sec: 6
                            name: "Sobre"
                            SRow {
                                sec: 6
                                label: "VYTRIX Optimizer"
                                hint: "Versão " + core.version + " · Windows x64"
                            }
                            SRow {
                                sec: 6
                                label: "Atualizações"
                                hint: updateManager.statusText.length > 0 ? updateManager.statusText : "Procura novas versões publicadas no GitHub. O repositório das releases tem de estar público."
                                GlassButton {
                                    text: "Procurar"
                                    busy: updateManager.checking || updateManager.blocking
                                    onClicked: updateManager.checkForUpdates()
                                }
                            }
                            SRow {
                                sec: 6
                                label: "Canal Beta"
                                hint: "Inclui versões de teste (pre-releases). Desligado: só versões estáveis."
                                GlassToggle {
                                    status: updateManager.betaChannel ? "on" : "off"
                                    onToggleRequested: w => updateManager.betaChannel = w
                                }
                            }
                            SRow {
                                sec: 6
                                label: "Licenças de terceiros"
                                hint: "Qt 6 (LGPL) e NVIDIA NVAPI. Detalhes na pasta de instalação."
                            }
                        }
                    }
                }
            }
        }
    }
}
