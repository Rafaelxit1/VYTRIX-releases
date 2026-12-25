pragma Singleton
import QtQuick

// Identidade visual do VYTRIX. Tudo o que é cor/medida/duração vive aqui.
QtObject {
    id: root

    // Ligados às definições em Main.qml
    property bool dark: true
    property bool animations: true
    property real motionScale: 1.0          // 1 = completo, 0.5 = reduzido
    property real glassOpacity: 0.55
    property bool glass: true               // Liquid Glass / Acrylic, ligado por omissão
    property string corners: "normal"       // soft | normal | sharp
    property string density: "comfortable"  // comfortable | compact
    property color accent: "#8a3dff"        // cor de destaque escolhida nas Settings

    // Base escura de aplicação Windows. O vidro é subtil: superfícies legíveis, sem néon.
    readonly property color bg: dark ? "#0e1014" : "#f3f4f6"
    readonly property color bgElevated: dark ? "#14171d" : "#ffffff"
    readonly property color text: dark ? "#f2f4f8" : "#12151b"
    readonly property color textDim: dark ? "#9aa3b2" : "#5b6472"

    readonly property real glassAlpha: glass ? (dark ? (0.70 + 0.22 * glassOpacity) : (0.78 + 0.18 * glassOpacity)) : 1.0
    readonly property color glassFill: dark ? Qt.rgba(0.086, 0.102, 0.129, glassAlpha) : Qt.rgba(1, 1, 1, glassAlpha)
    readonly property color glassFillStrong: dark ? Qt.rgba(0.106, 0.125, 0.157, glass ? Math.min(1, glassAlpha + 0.08) : 1) : Qt.rgba(0.97, 0.98, 0.99, glass ? Math.min(1, glassAlpha + 0.06) : 1)
    readonly property color glassSheen: Qt.rgba(1, 1, 1, 0)
    readonly property color glassSheenClear: Qt.rgba(1, 1, 1, 0)
    readonly property color glassBorder: glass ? (dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0.12, 0.16, 0.22, 0.12)) : (dark ? "#2a303a" : "#d5dbe3")
    readonly property color glassBorderHot: glass ? (dark ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(0.12, 0.16, 0.22, 0.22)) : (dark ? "#3a4250" : "#b7c0cc")
    readonly property color shadow: dark ? Qt.rgba(0, 0, 0, 0.22) : Qt.rgba(0.1, 0.12, 0.16, 0.08)
    readonly property color chip: dark ? Qt.rgba(1, 1, 1, glass ? 0.06 : 0.08) : "#eef1f5"
    readonly property color panelRaised: dark ? Qt.rgba(0.12, 0.14, 0.18, glass ? 0.88 : 1) : "#ffffff"
    readonly property color accentSoft: Qt.rgba(accent.r, accent.g, accent.b, dark ? 0.20 : 0.12)
    readonly property color divider: dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0.12, 0.18, 0.3, 0.10)
    readonly property color overlayScrim: dark ? Qt.rgba(0.02, 0.03, 0.06, 0.62) : Qt.rgba(0.08, 0.10, 0.16, 0.42)

    // Estados
    readonly property color success: "#3ddc84"  // ativo
    readonly property color danger: "#ff5c6c"   // erro
    readonly property color warning: "#ffb454"

    // Medidas
    readonly property real radius: corners === "soft" ? 12 : (corners === "sharp" ? 4 : 8)
    readonly property int rowHeight: density === "compact" ? 54 : 66
    readonly property int sidebarWide: 244
    readonly property int sidebarNarrow: 78

    // Animações (0 quando desativadas nas definições)
    readonly property int fast: animations ? Math.round(140 * motionScale) : 0
    readonly property int normal: animations ? Math.round(240 * motionScale) : 0
    readonly property int slow: animations ? Math.round(480 * motionScale) : 0

    // Definida em Main.qml a partir do Core (Segoe Fluent Icons no Win11, Segoe MDL2 Assets no Win10)
    property string iconFont: "Segoe Fluent Icons"
    readonly property string uiFont: "Segoe UI Variable"
    readonly property string uiFontFallback: "Segoe UI"

    // ---------------------------------------------------------------
    // Design tokens (Fase 16). Todos os componentes devem usar isto em vez de números soltos.
    // ---------------------------------------------------------------
    // Espaçamento (escala de 4 px)
    readonly property int sp1: 4
    readonly property int sp2: 8
    readonly property int sp3: 12
    readonly property int sp4: 16
    readonly property int sp5: 20
    readonly property int sp6: 24
    readonly property int sp8: 32
    readonly property int pageMargin: 28
    readonly property int cardPadding: 20
    readonly property int gap: 14            // espaço entre cartões

    // Tipografia (tamanho em px; os pesos usam Font.* )
    readonly property int fsEyebrow: 10
    readonly property int fsCaption: 11
    readonly property int fsBody: 13
    readonly property int fsLabel: 14
    readonly property int fsSection: 16
    readonly property int fsHeading: 20
    readonly property int fsTitle: 28
    readonly property int fsMetric: 28

    // Raios derivados do raio base (respeitam a definição "Cantos")
    readonly property real radiusSm: Math.max(6, radius * 0.5)
    readonly property real radiusMd: Math.max(8, radius * 0.7)
    readonly property real radiusLg: radius

    // Controlos
    readonly property int controlHeight: 36
    readonly property int controlHeightLg: 44
    readonly property real disabledOpacity: 0.45

    // Cores adicionais
    readonly property color info: "#4aa8ff"
    readonly property color textFaint: dark ? "#6f7a90" : "#7c879b"
    readonly property color focusRing: dark ? Qt.rgba(1, 1, 1, 0.88) : Qt.rgba(0.05, 0.1, 0.25, 0.85)
    readonly property color hoverFill: dark ? "#252b35" : "#e6eaef"
    readonly property color pressFill: dark ? "#2c333e" : "#dce1e8"
    function soft(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a === undefined ? (dark ? 0.16 : 0.12) : a);
    }
    function tone(kind) {
        switch (kind) {
        case "success":
            return success;
        case "error":
        case "danger":
            return danger;
        case "warning":
        case "warn":
            return warning;
        case "info":
            return info;
        default:
            return accent;
        }
    }
    // Ícone por tipo de mensagem: o estado nunca depende só da cor
    function toneIcon(kind) {
        switch (kind) {
        case "success":
            return "\uE73E";   // visto
        case "error":
        case "danger":
            return "\uEA39";  // erro
        case "warning":
        case "warn":
            return "\uE7BA";  // aviso
        default:
            return "\uE946";          // informação
        }
    }

    // Movimento: curvas e durações únicas
    readonly property int easeOut: Easing.OutCubic
    readonly property int easeInOut: Easing.InOutCubic
    readonly property int pressMs: animations ? Math.round(90 * motionScale) : 0
}
