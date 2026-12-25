import QtQuick
import Vytrix.UI

// Toggle ligado a uma definição REAL do RouteEngine + estado efetivo ao lado.
// A preferência (toggle) nunca é apresentada como estado operacional: o chip mostra o estado real.
Row {
    id: root
    property string key: ""
    readonly property bool wanted: routeEngine.settings[key] === true
    readonly property string eff: routeEngine.controlStatus[key] !== undefined ? routeEngine.controlStatus[key] : "Error"
    readonly property bool blocked: eff !== "Enabled" && eff !== "Disabled"
    spacing: 10

    RiskChip {
        anchors.verticalCenter: parent.verticalCenter
        customText: root.eff
        customColor: root.eff === "Enabled" ? Theme.success : root.eff === "Disabled" ? Theme.textDim
                   : root.eff === "Error" ? Theme.danger : Theme.warning
    }
    GlassToggle {
        anchors.verticalCenter: parent.verticalCenter
        // verde só se estiver realmente operacional; configurado mas bloqueado fica "off" visualmente
        status: root.wanted && !root.blocked ? "on" : "off"
        enabled: root.eff !== "Unavailable"
        onToggleRequested: (w) => routeEngine.setSetting(root.key, w)
    }
}
