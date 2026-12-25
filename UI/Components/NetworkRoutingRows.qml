import QtQuick
import QtQuick.Layouts
import Vytrix.UI

// Todas as linhas de Settings → Network Routing (reutilizado na página Gaming Route).
ColumnLayout {
    id: root
    spacing: 0
    implicitHeight: childrenRect.height

    SettingRow { Layout.fillWidth: true; label: "Otimização automática de jogos"
        hint: "Ativa uma vez. Ao clicar em «Jogar», o VYTRIX deteta o jogo, mede e gere o caminho que conseguir aplicar e verificar. Instalação nova: desligada."
        RouteSettingControl { key: "autoOptimize" } }
    SettingRow { Layout.fillWidth: true; label: "Ativar motor de rotas"; hint: "Liga a descoberta e as medições de rotas."
        RouteSettingControl { key: "smartRouteEngine" } }
    SettingRow { Layout.fillWidth: true; label: "Detetar jogos automaticamente"; hint: "Deteta o processo do jogo (nome, caminho e instante de criação). Só lê; não injeta nada."
        RouteSettingControl { key: "autoGameDetection" } }
    SettingRow { Layout.fillWidth: true; label: "Monitorização contínua"; hint: "Medição contínua do destino de diagnóstico, mesmo sem jogo, com histórico."
        RouteSettingControl { key: "liveMonitoring" } }
    SettingRow { Layout.fillWidth: true; label: "Escolher a melhor rota"; hint: "Permite escolher a melhor rota elegível (a direta ganha quando for a melhor)."
        RouteSettingControl { key: "autoSelectBest" } }
    SettingRow { Layout.fillWidth: true; label: "Medir outras interfaces locais"; hint: "Mede também outras interfaces locais físicas (Ethernet/Wi-Fi). Sem isto só existe a ligação direta."
        RouteSettingControl { key: "preferLocalInterface" } }
    SettingRow { Layout.fillWidth: true; label: "Trocar de rota automaticamente"; hint: "Troca com histerese: 3 janelas, melhoria mínima, cooldown. Precisa de administrador e do modo «Best Local Interface»."
        RouteSettingControl { key: "autoSwitching" } }
    SettingRow { Layout.fillWidth: true; label: "Adiar mudanças que cortam a ligação"; hint: "Mudar de interface altera o IP de origem e pode cortar a partida: só se muda a meio com degradação sustentada e se isto estiver desligado."
        RouteSettingControl { key: "deferDisruptive" } }
    SettingRow { Layout.fillWidth: true; label: "Bloquear alterações automáticas"; hint: "Impede qualquer alteração automática até desligares."
        RouteSettingControl { key: "manualLock" } }
    SettingRow { Layout.fillWidth: true; label: "Repor ao fechar o jogo"; hint: "Ao fechar o jogo remove as rotas criadas pelo VYTRIX."
        RouteSettingControl { key: "restoreOnGameExit" } }
    SettingRow { Layout.fillWidth: true; label: "Voltar à ligação direta se falhar"; hint: "Se uma rota falhar a verificação, volta à ligação anterior."
        RouteSettingControl { key: "fallbackToDirect" } }
    SettingRow { Layout.fillWidth: true; label: "Notificar mudanças de rota"; hint: "Notifica cada mudança real e o motivo."
        RouteSettingControl { key: "notifications" } }

    SettingRow { Layout.fillWidth: true; label: "Modo"; hint: "Monitor Only só mede e recomenda (por omissão)."
        Segmented {
            current: String(routeEngine.settings.mode)
            options: [{ v: "monitor", t: "Só monitorizar" }, { v: "local", t: "Melhor interface local" }, { v: "lock", t: "Bloqueado" }]
            onPicked: (v) => routeEngine.setSetting("mode", v)
        } }
    SettingRow { Layout.fillWidth: true; label: "Região de teste"; hint: "Auto mede os três endpoints de diagnóstico europeus e usa o mais rápido."
        Segmented {
            current: String(routeEngine.settings.region)
            options: [{ v: "auto", t: "Auto" }, { v: "EU-GB", t: "UK" }, { v: "EU-FR", t: "FR" }, { v: "EU-DE", t: "DE" }]
            onPicked: (v) => routeEngine.setSetting("region", v)
        } }
    SettingRow { Layout.fillWidth: true; label: "Intervalo de amostragem"; hint: "Cada ronda envia 4 sondas por caminho; sem flood."
        Segmented {
            current: String(routeEngine.settings.intervalSec)
            options: [{ v: "3", t: "3 s" }, { v: "5", t: "5 s" }, { v: "10", t: "10 s" }, { v: "30", t: "30 s" }]
            onPicked: (v) => routeEngine.setSetting("intervalSec", parseInt(v))
        } }
    SettingRow { Layout.fillWidth: true; label: "Amostras mínimas por janela"; hint: "Abaixo disto a rota é «Insufficient samples» e nunca é escolhida."
        Segmented {
            current: String(routeEngine.settings.minSamples)
            options: [{ v: "8", t: "8" }, { v: "12", t: "12" }, { v: "20", t: "20" }]
            onPicked: (v) => routeEngine.setSetting("minSamples", parseInt(v))
        } }
    SettingRow { Layout.fillWidth: true; label: "Melhoria mínima para trocar"; hint: "Precisa de ambos: ≥ percentagem e ≥ milissegundos no P95."
        Segmented {
            current: String(routeEngine.settings.minImprovePct)
            options: [{ v: "12", t: "12 % · 8 ms" }, { v: "20", t: "20 %" }, { v: "30", t: "30 %" }]
            onPicked: (v) => routeEngine.setSetting("minImprovePct", parseInt(v))
        } }
}
