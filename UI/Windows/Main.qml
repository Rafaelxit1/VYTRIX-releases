import QtQuick
import QtQuick.Layouts
import QtQuick.Effects
import QtQuick.Window
import Vytrix.UI

Window {
    id: win

    width: 1280
    height: 800
    minimumWidth: 1000
    minimumHeight: 640
    visible: !core.startHidden
    title: "VYTRIX"
    flags: Qt.Window | Qt.FramelessWindowHint
    color: appSettings.acrylic ? "transparent" : Theme.bg

    property int page: 0

    // Código de navegação: grupo * 10 + subaba (ex.: 12 = Internet › Conexões).
    function goTo(code) {
        var group = Math.floor(code / 10);
        var sub = code % 10;
        if (group === 1)
            internetHub.index = sub;
        else if (group === 4)
            systemHub.index = sub;
        page = group;
    }
    property bool acrylicWorks: false

    function applyEffects() {
        acrylicWorks = windowEffects.apply(win, appSettings.acrylic, appSettings.darkMode);
    }

    Component.onCompleted: Qt.callLater(applyEffects)
    onVisibleChanged: if (visible)
        Qt.callLater(applyEffects)

    // X da janela: vai para os ícones ocultos (bandeja) ou fecha por completo, conforme as Settings.
    onClosing: close => {
        // Durante a atualização a janela não pode ser fechada pelos meios normais.
        if (updateManager.blocking && !core.quitting) {
            close.accepted = false;
            return;
        }
        if (appSettings.closeToTray && !core.quitting) {
            close.accepted = false;
            win.hide();
            tray.notifyHidden();
        } else {
            core.quit();
        }
    }

    // Clique no ícone da bandeja / segunda execução do .exe -> mostra a janela.
    Connections {
        target: tray
        function onShowRequested() {
            win.show();
            win.raise();
            win.requestActivate();
        }
    }

    // Definições -> Tema
    Binding {
        target: Theme
        property: "iconFont"
        value: core.iconFont
    }
    Binding {
        target: Theme
        property: "dark"
        value: appSettings.darkMode
    }
    Binding {
        target: Theme
        property: "animations"
        value: appSettings.animations
    }
    Binding {
        target: Theme
        property: "glassOpacity"
        value: appSettings.glassOpacity
    }
    Binding {
        target: Theme
        property: "glass"
        value: appSettings.acrylic
    }
    Binding {
        target: Theme
        property: "accent"
        value: appSettings.accentColor
    }
    Binding {
        target: Theme
        property: "motionScale"
        value: appSettings.motion === "reduced" ? 0.5 : 1.0
    }
    Binding {
        target: Theme
        property: "corners"
        value: appSettings.corners
    }
    Binding {
        target: Theme
        property: "density"
        value: appSettings.density
    }

    Connections {
        target: appSettings
        function onAcrylicChanged() {
            win.applyEffects();
        }
        function onDarkModeChanged() {
            win.applyEffects();
        }
    }

    // Fundo
    Rectangle {
        anchors.fill: parent
        color: Theme.bg
        opacity: (appSettings.acrylic && win.acrylicWorks) ? 0.62 : 1
        Behavior on opacity {
            NumberAnimation {
                duration: Theme.normal
            }
        }
    }

    readonly property bool ambientRunning: appSettings.ambientBackground
                                           && !appSettings.liteMode
                                           && Theme.animations
                                           && win.visible
                                           && win.visibility !== Window.Minimized
                                           && win.visibility !== Window.Hidden
                                           && gameAgent.runningCount === 0

    AmbientBackground {
        id: ambient
        anchors.fill: parent
        running: win.ambientRunning
        visible: appSettings.ambientBackground && !appSettings.liteMode
    }

    Item {
        anchors.fill: parent
        z: 45
        HoverHandler {
            id: ambientPointer
            acceptedButtons: Qt.NoButton
            onHoveredChanged: ambient.pointerInside = hovered
            onPointChanged: {
                ambient.pointerX = point.position.x
                ambient.pointerY = point.position.y
                ambient.pointerInside = hovered
            }
        }
    }

    // Fundo (Settings > Aparência). O "modo leve" desliga o desfoque por completo.
    readonly property bool fancyBackground: appSettings.background !== "solid" && !appSettings.liteMode

    // Orbes: luzes de cor desfocadas por trás do vidro
    Item {
        id: orbs
        anchors.fill: parent
        visible: false

        Rectangle {
            x: -140
            y: -100
            width: 560
            height: 560
            radius: 280
            color: "#2f6bff"
        }
        Rectangle {
            x: orbs.width - 420
            y: orbs.height - 400
            width: 520
            height: 520
            radius: 260
            color: Theme.accent
        }
        Rectangle {
            x: orbs.width * 0.45
            y: -180
            width: 400
            height: 400
            radius: 200
            color: "#00c2a8"
        }
    }

    // Aurora: faixas largas e inclinadas
    Item {
        id: aurora
        anchors.fill: parent
        visible: false

        Rectangle {
            x: -200
            y: aurora.height * 0.15
            width: aurora.width * 1.4
            height: 170
            radius: 85
            rotation: -14
            color: Theme.accent
        }
        Rectangle {
            x: -120
            y: aurora.height * 0.45
            width: aurora.width * 1.3
            height: 140
            radius: 70
            rotation: -10
            color: "#00c2a8"
        }
        Rectangle {
            x: -80
            y: aurora.height * 0.72
            width: aurora.width * 1.2
            height: 120
            radius: 60
            rotation: -16
            color: "#2f6bff"
        }
    }

    MultiEffect {
        anchors.fill: parent
        visible: win.fancyBackground
        source: appSettings.background === "aurora" ? aurora : orbs
        blurEnabled: true
        blur: 0.35 + 0.65 * appSettings.glassBlur
        blurMax: 64
        opacity: Theme.dark ? 0.56 : 0.40
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            Layout.fillHeight: true
            current: win.page
            onSelected: index => win.page = index
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            TitleBar {
                Layout.fillWidth: true
                window: win
                onSearchRequested: commandPalette.open()
            }

            StackLayout {
                id: pages
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: Theme.pageMargin
                Layout.rightMargin: Theme.pageMargin
                Layout.bottomMargin: Theme.pageMargin
                Layout.topMargin: Theme.sp2
                currentIndex: win.page
                opacity: 1
                transform: Translate { id: pageShift; y: 0 }

                onCurrentIndexChanged: {
                    if (!Theme.animations)
                        return
                    pageEnter.restart()
                }

                ParallelAnimation {
                    id: pageEnter
                    NumberAnimation { target: pages; property: "opacity"; from: 0; to: 1; duration: Theme.normal; easing.type: Theme.easeOut }
                    NumberAnimation { target: pageShift; property: "y"; from: 10; to: 0; duration: Theme.normal; easing.type: Theme.easeOut }
                }

                DashboardPage {
                    onNavigateRequested: code => win.goTo(code)
                }
                TabbedHub {
                    id: internetHub
                    tabs: [
                        {
                            v: "net",
                            t: "Rede"
                        },
                        {
                            v: "dns",
                            t: "DNS"
                        },
                        {
                            v: "conn",
                            t: "Conexões"
                        },
                        {
                            v: "route",
                            t: "Rota de jogos"
                        }
                    ]
                    NetworkPage {}
                    DnsPage {}
                    ConnectionsPage {}
                    GamingRoutePage {}
                }
                TweaksPage {
                    id: tweaksPage
                }
                GameAgentPage {}
                TabbedHub {
                    id: systemHub
                    tabs: [
                        {
                            v: "sys",
                            t: "Sistema"
                        },
                        {
                            v: "ram",
                            t: "Memória"
                        }
                    ]
                    SystemPage {}
                    RamPage {}
                }
                MaintenancePage {}
                SettingsPage {}
            }
        }
    }

    NotificationToast {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 56
        anchors.rightMargin: 24
    }

    IntroOverlay {
        anchors.fill: parent
        z: 50
    }

    // Faixa de atualização: bloqueia a interface enquanto a atualização decorre.
    UpdateOverlay {
        anchors.fill: parent
        window: win
        z: 70
    }

    ResizeEdges {
        anchors.fill: parent
        window: win
        z: 60
    }

    CommandPalette {
        id: commandPalette
        anchors.fill: parent
        onNavigate: code => win.goTo(code)
        onActionRequested: action => {
            if (action === "overlay") {
                appSettings.gameOverlayEnabled = !appSettings.gameOverlayEnabled;
            } else if (action === "dark") {
                appSettings.darkMode = true;
            } else if (action === "light") {
                appSettings.darkMode = false;
            } else if (action === "lite") {
                appSettings.liteMode = !appSettings.liteMode;
            } else if (action === "reducedMotion") {
                appSettings.motion = appSettings.motion === "reduced" ? "full" : "reduced";
            }
        }
        onTweakRequested: (tweakId, title) => {
            win.page = 2;
            tweaksPage.focusTweakSearch(title);
        }
    }

    Shortcut {
        sequence: "Ctrl+K"
        onActivated: commandPalette.open()
    }

    OverlayWindow {}
}
