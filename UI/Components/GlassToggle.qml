import QtQuick
import Vytrix.UI

// Toggle padrão de TODO o VYTRIX.
// Fluxo: clique -> "processing" (animação) -> o Core executa e verifica -> "on" / volta a "off".
// O estado (status) vem sempre do Core; o toggle nunca "assume" que correu bem.
FocusScope {
    id: root

    activeFocusOnTab: true
    Accessible.role: Accessible.CheckBox
    Accessible.name: "Interruptor"
    Accessible.checked: status === "on"
    Accessible.onToggleAction: if (status !== "processing") toggleRequested(status !== "on")
    Keys.onSpacePressed: if (status !== "processing") toggleRequested(status !== "on")
    Keys.onReturnPressed: if (status !== "processing") toggleRequested(status !== "on")

    property string status: "off"   // "off" | "processing" | "on"
    signal toggleRequested(bool wanted)

    implicitWidth: 52
    implicitHeight: 30
    opacity: enabled ? 1 : Theme.disabledOpacity
    scale: toggleMouse.pressed ? 0.96 : 1
    Behavior on scale { NumberAnimation { duration: Theme.pressMs; easing.type: Easing.OutCubic } }

    readonly property color offColor: Theme.dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0.35, 0.4, 0.5, 0.28)

    Rectangle {
        id: track
        anchors.fill: parent
        radius: height / 2
        color: root.status === "on" ? Theme.success
             : root.status === "processing" ? Theme.accent
             : root.offColor
        border.width: 1
        border.color: toggleHover.hovered ? Theme.glassBorderHot : Theme.glassBorder
        Behavior on border.color { ColorAnimation { duration: Theme.fast } }

        Behavior on color { ColorAnimation { duration: Theme.normal } }

        Rectangle {
            id: knob
            width: 22
            height: 22
            radius: 11
            anchors.verticalCenter: parent.verticalCenter
            color: "#f7f8fc"
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, 0.08)
            x: root.status === "on" ? track.width - width - 4
             : root.status === "processing" ? (track.width - width) / 2
             : 4

            Behavior on x { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }

            // Spinner de processamento
            Canvas {
                id: spinner
                anchors.centerIn: parent
                width: 18
                height: 18
                visible: root.status === "processing"
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    ctx.strokeStyle = Theme.accent
                    ctx.lineWidth = 2.5
                    ctx.lineCap = "round"
                    ctx.beginPath()
                    ctx.arc(9, 9, 6.5, 0, Math.PI * 1.45)
                    ctx.stroke()
                }
                Component.onCompleted: requestPaint()

                RotationAnimator on rotation {
                    from: 0
                    to: 360
                    duration: 800
                    loops: Animation.Infinite
                    running: spinner.visible
                }
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: height / 2
        color: "transparent"
        border.width: 2
        border.color: Theme.focusRing
        visible: root.activeFocus
    }

    HoverHandler {
        id: toggleHover
        cursorShape: Qt.PointingHandCursor
    }
    MouseArea {
        id: toggleMouse
        anchors.fill: parent
        enabled: root.status !== "processing"
        cursorShape: Qt.PointingHandCursor
        onClicked: root.toggleRequested(root.status !== "on")
    }
}
