import QtQuick
import Vytrix.UI

// Botão de aplicação Windows. primary = ação principal; danger = ação destrutiva.
FocusScope {
    id: root

    property string text: ""
    property string icon: ""
    property bool primary: false
    property bool danger: false
    property bool busy: false
    signal clicked

    activeFocusOnTab: true
    implicitHeight: Theme.controlHeight
    implicitWidth: Math.max(76, content.implicitWidth + 28)
    opacity: enabled ? 1 : Theme.disabledOpacity
    scale: press.pressed && interactive ? 0.97 : 1
    Behavior on scale { NumberAnimation { duration: Theme.pressMs; easing.type: Easing.OutCubic } }

    readonly property color tone: danger ? Theme.danger : Theme.accent
    readonly property bool interactive: enabled && !busy

    function trigger() {
        if (interactive)
            clicked();
    }

    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: trigger()
    Keys.onSpacePressed: trigger()
    Keys.onReturnPressed: trigger()
    Keys.onEnterPressed: trigger()

    Rectangle {
        id: bg
        anchors.fill: parent
        radius: Theme.radiusSm
        color: root.primary ? (press.pressed ? Qt.darker(root.tone, 1.15) : (hover.hovered ? Qt.lighter(root.tone, 1.08) : root.tone)) : (press.pressed ? Theme.pressFill : (hover.hovered ? Theme.hoverFill : Theme.chip))
        border.width: 1
        border.color: root.primary ? (hover.hovered ? Qt.lighter(root.tone, 1.18) : Qt.darker(root.tone, 1.2)) : (root.danger && hover.hovered ? Theme.danger : (hover.hovered ? Theme.glassBorderHot : Theme.glassBorder))
        Behavior on border.color { ColorAnimation { duration: Theme.fast } }
        Behavior on color {
            ColorAnimation {
                duration: Theme.fast
            }
        }
    }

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

        Canvas {
            id: spin
            width: 14
            height: 14
            visible: root.busy
            anchors.verticalCenter: parent.verticalCenter
            onPaint: {
                var c = getContext("2d");
                c.reset();
                c.strokeStyle = root.primary ? "#ffffff" : Theme.text;
                c.lineWidth = 2;
                c.lineCap = "round";
                c.beginPath();
                c.arc(7, 7, 5, 0, Math.PI * 1.4);
                c.stroke();
            }
            Component.onCompleted: requestPaint()
            RotationAnimator on rotation {
                from: 0
                to: 360
                duration: 900
                loops: Animation.Infinite
                running: root.busy
            }
        }
        Text {
            visible: root.icon !== "" && !root.busy
            text: root.icon
            font.family: Theme.iconFont
            font.pixelSize: Theme.fsLabel
            color: root.primary ? "#ffffff" : (root.danger ? Theme.danger : Theme.text)
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            text: root.text
            font.pixelSize: Theme.fsBody
            font.weight: Font.DemiBold
            color: root.primary ? "#ffffff" : (root.danger ? Theme.danger : Theme.text)
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    HoverHandler {
        id: hover
        cursorShape: root.interactive ? Qt.PointingHandCursor : Qt.ArrowCursor
    }
    MouseArea {
        id: press
        anchors.fill: parent
        preventStealing: false
        onClicked: root.trigger()
    }
}
