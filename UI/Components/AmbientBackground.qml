import QtQuick
import QtQuick.Effects
import Vytrix.UI

// Fundo ambiente subtil: orbes lentos, partículas leves e brilho que segue o rato.
// A animação pára quando `running` é falso (jogo ativo, janela oculta, modo leve).
Item {
    id: root

    property bool running: true
    property real pointerX: width * 0.62
    property real pointerY: height * 0.38
    property bool pointerInside: false

    clip: true

    readonly property real parallaxX: pointerInside ? ((pointerX / Math.max(1, width)) - 0.5) * 18 : 0
    readonly property real parallaxY: pointerInside ? ((pointerY / Math.max(1, height)) - 0.5) * 14 : 0
    readonly property real glowTargetX: pointerInside ? pointerX : width * 0.58
    readonly property real glowTargetY: pointerInside ? pointerY : height * 0.34

    property real glowX: glowTargetX
    property real glowY: glowTargetY

    Timer {
        interval: 32
        repeat: true
        running: root.running && root.visible
        onTriggered: {
            root.glowX += (root.glowTargetX - root.glowX) * 0.18
            root.glowY += (root.glowTargetY - root.glowY) * 0.18
        }
    }

    Item {
        id: field
        anchors.fill: parent
        transform: Translate {
            x: root.parallaxX
            y: root.parallaxY
            Behavior on x { NumberAnimation { duration: root.running ? 280 : 0; easing.type: Easing.OutCubic } }
            Behavior on y { NumberAnimation { duration: root.running ? 280 : 0; easing.type: Easing.OutCubic } }
        }

        Repeater {
            model: [
                { x: -0.08, y: -0.12, s: 0.46, c: "#3a2a6a", o: 0.34, dx: 46, dy: 28, t: 22000 },
                { x: 0.62, y: 0.48, s: 0.42, c: "#243656", o: 0.30, dx: -38, dy: -32, t: 26000 },
                { x: 0.38, y: -0.18, s: 0.34, c: "#2a3358", o: 0.26, dx: 30, dy: 36, t: 19000 },
                { x: 0.08, y: 0.58, s: 0.30, c: "#2c2450", o: 0.22, dx: 34, dy: -24, t: 24000 },
                { x: 0.74, y: 0.04, s: 0.28, c: "#1e3a52", o: 0.20, dx: -28, dy: 30, t: 21000 }
            ]
            delegate: Item {
                id: orb
                required property var modelData
                width: Math.max(220, root.width * modelData.s)
                height: width
                x: root.width * modelData.x
                y: root.height * modelData.y

                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: orb.modelData.c
                    opacity: orb.modelData.o
                }

                SequentialAnimation {
                    running: root.running && root.visible
                    loops: Animation.Infinite
                    NumberAnimation { target: orb; property: "x"; to: root.width * orb.modelData.x + orb.modelData.dx; duration: orb.modelData.t; easing.type: Easing.InOutSine }
                    NumberAnimation { target: orb; property: "x"; to: root.width * orb.modelData.x; duration: orb.modelData.t; easing.type: Easing.InOutSine }
                }
                SequentialAnimation {
                    running: root.running && root.visible
                    loops: Animation.Infinite
                    NumberAnimation { target: orb; property: "y"; to: root.height * orb.modelData.y + orb.modelData.dy; duration: Math.round(orb.modelData.t * 1.15); easing.type: Easing.InOutSine }
                    NumberAnimation { target: orb; property: "y"; to: root.height * orb.modelData.y; duration: Math.round(orb.modelData.t * 1.15); easing.type: Easing.InOutSine }
                }
            }
        }

        Repeater {
            model: 14
            delegate: Rectangle {
                id: mote
                required property int index
                width: 3 + (index % 3)
                height: width
                radius: width / 2
                color: index % 2 === 0 ? "#8ea0c8" : "#9b8ec4"
                opacity: 0.10 + (index % 4) * 0.03
                x: (root.width * ((index * 73) % 100)) / 100
                y: (root.height * ((index * 41) % 100)) / 100

                SequentialAnimation {
                    running: root.running && root.visible
                    loops: Animation.Infinite
                    NumberAnimation { target: mote; property: "y"; to: mote.y - 18 - (index % 5) * 4; duration: 7000 + index * 380; easing.type: Easing.InOutSine }
                    NumberAnimation { target: mote; property: "y"; to: mote.y; duration: 7000 + index * 380; easing.type: Easing.InOutSine }
                }
                SequentialAnimation {
                    running: root.running && root.visible
                    loops: Animation.Infinite
                    NumberAnimation { target: mote; property: "opacity"; to: 0.06; duration: 3200 + index * 90; easing.type: Easing.InOutSine }
                    NumberAnimation { target: mote; property: "opacity"; to: 0.16; duration: 3200 + index * 90; easing.type: Easing.InOutSine }
                }
            }
        }
    }

    MultiEffect {
        anchors.fill: parent
        source: field
        blurEnabled: true
        blur: 0.72
        blurMax: 64
        opacity: 0.92
    }

    Rectangle {
        width: 340
        height: 340
        radius: 170
        x: root.glowX - width / 2
        y: root.glowY - height / 2
        color: Theme.accent
        opacity: root.pointerInside ? 0.11 : 0.06
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
    }
    Rectangle {
        width: 180
        height: 180
        radius: 90
        x: root.glowX - width / 2
        y: root.glowY - height / 2
        color: "#6f86c9"
        opacity: root.pointerInside ? 0.10 : 0.05
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
    }
}
