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
    property string corners: "normal"       // soft | normal | sharp
    property string density: "comfortable"  // comfortable | compact
    property color accent: "#8a3dff"        // cor de destaque escolhida nas Settings

    // Base
    readonly property color bg: dark ? "#07080d" : "#e8ecf4"
    readonly property color text: dark ? "#f3f6fc" : "#0e121b"
    readonly property color textDim: dark ? "#9ba5ba" : "#566176"

    // Liquid Glass
    readonly property color glassFill: dark ? Qt.rgba(1, 1, 1, 0.035 + 0.11 * glassOpacity)
                                            : Qt.rgba(1, 1, 1, 0.30 + 0.45 * glassOpacity)
    readonly property color glassSheen: dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(1, 1, 1, 0.55)
    readonly property color glassSheenClear: Qt.rgba(1, 1, 1, 0)
    readonly property color glassBorder: dark ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0.2, 0.25, 0.4, 0.14)
    readonly property color glassBorderHot: dark ? Qt.rgba(1, 1, 1, 0.30) : Qt.rgba(0.2, 0.3, 0.6, 0.35)
    readonly property color shadow: dark ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(0.1, 0.15, 0.3, 0.12)
    readonly property color chip: dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0.2, 0.25, 0.4, 0.08)
    readonly property color panelRaised: dark ? "#111522" : "#f6f8fd"
    readonly property color accentSoft: Qt.rgba(accent.r, accent.g, accent.b, dark ? 0.18 : 0.12)
    readonly property color divider: dark ? Qt.rgba(1, 1, 1, 0.075) : Qt.rgba(0.12, 0.18, 0.3, 0.10)

    // Estados
    readonly property color success: "#3ddc84"  // ativo
    readonly property color danger: "#ff5c6c"   // erro
    readonly property color warning: "#ffb454"

    // Medidas
    readonly property real radius: corners === "soft" ? 24 : (corners === "sharp" ? 8 : 18)
    readonly property int rowHeight: density === "compact" ? 56 : 68
    readonly property int sidebarWide: 236
    readonly property int sidebarNarrow: 76

    // Animações (0 quando desativadas nas definições)
    readonly property int fast: animations ? Math.round(140 * motionScale) : 0
    readonly property int normal: animations ? Math.round(260 * motionScale) : 0
    readonly property int slow: animations ? Math.round(520 * motionScale) : 0

    // Definida em Main.qml a partir do Core (Segoe Fluent Icons no Win11, Segoe MDL2 Assets no Win10)
    property string iconFont: "Segoe Fluent Icons"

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
    readonly property int fsMetric: 26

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
    readonly property color textFaint: dark ? "#6c768b" : "#7c879b"
    readonly property color focusRing: dark ? Qt.rgba(1, 1, 1, 0.85) : Qt.rgba(0.05, 0.1, 0.25, 0.85)
    readonly property color hoverFill: dark ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(1, 1, 1, 0.55)
    readonly property color pressFill: dark ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(1, 1, 1, 0.75)
    function soft(c, a) { return Qt.rgba(c.r, c.g, c.b, a === undefined ? (dark ? 0.16 : 0.12) : a) }
    function tone(kind) {
        switch (kind) {
        case "success": return success
        case "error": case "danger": return danger
        case "warning": case "warn": return warning
        case "info": return info
        default: return accent
        }
    }
    // Ícone por tipo de mensagem: o estado nunca depende só da cor
    function toneIcon(kind) {
        switch (kind) {
        case "success": return "\uE73E"   // visto
        case "error": case "danger": return "\uEA39"  // erro
        case "warning": case "warn": return "\uE7BA"  // aviso
        default: return "\uE946"          // informação
        }
    }

    // Movimento: curvas e durações únicas
    readonly property int easeOut: Easing.OutCubic
    readonly property int easeInOut: Easing.InOutCubic
    readonly property int pressMs: animations ? Math.round(90 * motionScale) : 0
}
