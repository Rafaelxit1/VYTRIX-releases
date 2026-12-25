import QtQuick
import QtQuick.Controls as Controls
import Vytrix.UI

// Barra de scroll discreta. O polegar é clicável e arrastável; a área de toque fica dentro da vista.
Controls.ScrollBar {
    id: bar

    policy: Controls.ScrollBar.AsNeeded
    interactive: true
    hoverEnabled: true
    minimumSize: 0.12
    implicitWidth: orientation === Qt.Vertical ? 12 : 0
    implicitHeight: orientation === Qt.Horizontal ? 12 : 0
    padding: 2
    z: 20

    contentItem: Rectangle {
        implicitWidth: 6
        implicitHeight: 6
        radius: 3
        color: bar.pressed ? Theme.accent : (bar.hovered ? Theme.text : Theme.textDim)
        opacity: bar.pressed ? 0.95 : (bar.hovered ? 0.75 : (bar.active ? 0.5 : 0.32))
        Behavior on opacity {
            NumberAnimation {
                duration: Theme.fast
            }
        }
        Behavior on color {
            ColorAnimation {
                duration: Theme.fast
            }
        }
    }
    background: Rectangle {
        implicitWidth: 12
        implicitHeight: 12
        color: "transparent"
    }
}
