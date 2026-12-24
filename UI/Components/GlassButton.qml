import QtQuick
import Vytrix.UI

// Botão de vidro. primary = ação principal; danger = ação destrutiva; busy = a processar (bloqueia cliques).
// Estados: normal, hover, pressed, focus (teclado), disabled, busy.
FocusScope {
    id: root

    property string text: ""
    property string icon: ""         // glifo opcional (fonte de ícones do tema)
    property bool primary: false
    property bool danger: false
    property bool busy: false
    signal clicked()

    activeFocusOnTab: true
    implicitHeight: Theme.controlHeight
    implicitWidth: Math.max(72, content.implicitWidth + 32)
    opacity: enabled ? 1 : Theme.disabledOpacity
    scale: press.pressed && enabled && !busy ? 0.97 : 1.0
    Behavior on scale { NumberAnimation { duration: Theme.pressMs; easing.type: Theme.easeOut } }

    readonly property color tone: danger ? Theme.danger : Theme.accent
    readonly property bool interactive: enabled && !busy

    function trigger() { if (interactive) clicked() }

    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: trigger()
    Keys.onSpacePressed: trigger()
    Keys.onReturnPressed: trigger()
    Keys.onEnterPressed: trigger()

    Rectangle {
        id: bg
        anchors.fill: parent
        radius: Theme.radiusSm + 2
        color: root.primary
               ? Qt.rgba(root.tone.r, root.tone.g, root.tone.b, press.pressed ? 0.60 : (hover.hovered ? 0.46 : 0.34))
               : (press.pressed ? Theme.pressFill : (hover.hovered ? Theme.hoverFill : Theme.chip))
        border.width: 1
        border.color: root.primary ? Qt.rgba(root.tone.r, root.tone.g, root.tone.b, 0.75)
                                   : (root.danger && hover.hovered ? Theme.danger : Theme.glassBorder)
        Behavior on color { ColorAnimation { duration: Theme.fast } }
        Behavior on border.color { ColorAnimation { duration: Theme.fast } }
    }

    // Anel de foco: a ligação por Tab é a única forma de o botão ficar com foco
    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: bg.radius + 3
        color: "transparent"
        border.width: 2
        border.color: Theme.focusRing
        visible: root.activeFocus
    }

    Row {
        id: content
        anchors.centerIn: parent
        spacing: 8

        // Indicador de processamento
        Canvas {
            id: spin
            width: 14; height: 14
            visible: root.busy
            anchors.verticalCenter: parent.verticalCenter
            onPaint: {
                var c = getContext("2d"); c.reset()
                c.strokeStyle = Theme.text; c.lineWidth = 2; c.lineCap = "round"
                c.beginPath(); c.arc(7, 7, 5, 0, Math.PI * 1.4); c.stroke()
            }
            Component.onCompleted: requestPaint()
            RotationAnimator on rotation { from: 0; to: 360; duration: 900; loops: Animation.Infinite; running: root.busy }
        }
        Text {
            visible: root.icon !== "" && !root.busy
            text: root.icon
            font.family: Theme.iconFont
            font.pixelSize: Theme.fsLabel
            color: root.danger ? Theme.danger : Theme.text
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            text: root.text
            font.pixelSize: Theme.fsBody
            font.weight: Font.Medium
            color: root.primary ? Theme.text : (root.danger ? Theme.danger : Theme.text)
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    HoverHandler { id: hover; cursorShape: root.interactive ? Qt.PointingHandCursor : Qt.ArrowCursor }
    MouseArea {
        id: press
        anchors.fill: parent
        onClicked: root.trigger()
    }
}
