import QtQuick
import QtQuick.Controls as Controls
import Vytrix.UI

// Barra de scroll discreta (substitui a barra branca nativa do Windows).
// Fina quando está parada, engrossa ao passar o rato, esconde-se se não houver o que rolar.
Controls.ScrollBar {
    id: bar

    policy: Controls.ScrollBar.AsNeeded
    minimumSize: 0.08
    implicitWidth: orientation === Qt.Vertical ? 10 : 0
    implicitHeight: orientation === Qt.Horizontal ? 10 : 0
    padding: 2
    // fica na margem da página, fora dos cartões
    x: orientation === Qt.Vertical && parent ? parent.width - width + 14 : 0

    contentItem: Rectangle {
        implicitWidth: 6
        implicitHeight: 6
        radius: 3
        color: bar.pressed ? Theme.accent : (bar.hovered ? Theme.text : Theme.textDim)
        opacity: bar.pressed ? 0.9 : (bar.hovered ? 0.65 : (bar.active ? 0.45 : 0.25))
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }
    background: Item { }
}
