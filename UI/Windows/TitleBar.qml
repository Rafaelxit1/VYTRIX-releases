import QtQuick
import QtQuick.Window
import Vytrix.UI

Item {
    id: root

    property Window window
    signal searchRequested()

    implicitHeight: 52

    function toggleMaximize() {
        if (!window) return
        window.visibility = (window.visibility === Window.Maximized) ? Window.Windowed : Window.Maximized
    }

    DragHandler {
        target: null
        // Só a barra de título move a janela; o conteúdo das páginas fica livre para scroll e arrasto.
        grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.CanTakeOverFromHandlersOfDifferentType
        onActiveChanged: if (active && root.window) root.window.startSystemMove()
    }
    TapHandler { onDoubleTapped: root.toggleMaximize() }

    Row {
        anchors.left: parent.left
        anchors.leftMargin: Theme.pageMargin
        anchors.verticalCenter: parent.verticalCenter
        spacing: 12

        Text {
            text: "VYTRIX"
            font.pixelSize: Theme.fsCaption + 1
            font.weight: Font.Bold
            font.letterSpacing: 2.4
            color: Theme.textDim
            anchors.verticalCenter: parent.verticalCenter
        }
        Rectangle {
            id: searchChip
            width: 168
            height: 32
            radius: 11
            color: searchHover.hovered ? Theme.hoverFill : Theme.chip
            border.width: 1
            border.color: searchHover.hovered ? Theme.glassBorderHot : Theme.glassBorder
            anchors.verticalCenter: parent.verticalCenter
            Behavior on color { ColorAnimation { duration: Theme.fast } }
            Behavior on border.color { ColorAnimation { duration: Theme.fast } }
            Row {
                anchors.centerIn: parent
                spacing: 8
                Text { text: "\uE721"; font.family: Theme.iconFont; font.pixelSize: 12; color: Theme.textDim }
                Text { text: "Pesquisar"; font.pixelSize: Theme.fsCaption; color: Theme.textDim }
                Rectangle {
                    width: kbd.implicitWidth + 10
                    height: 18
                    radius: 5
                    color: Theme.soft(Theme.accent, 0.18)
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        id: kbd
                        anchors.centerIn: parent
                        text: "Ctrl K"
                        font.pixelSize: Theme.fsEyebrow
                        color: Theme.text
                        font.weight: Font.DemiBold
                    }
                }
            }
            HoverHandler { id: searchHover; cursorShape: Qt.PointingHandCursor }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.searchRequested() }
            Accessible.role: Accessible.Button
            Accessible.name: "Pesquisar"
        }
    }

    // Botão Update: só existe quando há uma versão estável mais recente com pacote válido.
    Rectangle {
        id: updateButton
        visible: updateManager.updateAvailable
        anchors.right: windowButtons.left
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        height: 32
        width: updateRow.implicitWidth + 28
        radius: 11
        color: updateMouse.pressed ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.62)
               : (updateHover.hovered ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.48)
                                      : Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.34))
        border.width: 1
        border.color: updateHover.hovered ? Theme.glassBorderHot : Theme.accent
        scale: updateMouse.pressed ? 0.97 : 1
        Behavior on color { ColorAnimation { duration: Theme.fast } }
        Behavior on scale { NumberAnimation { duration: Theme.pressMs; easing.type: Theme.easeOut } }

        SequentialAnimation on opacity {
            running: updateButton.visible && Theme.animations
            loops: Animation.Infinite
            NumberAnimation { from: 1; to: 0.78; duration: 900; easing.type: Easing.InOutQuad }
            NumberAnimation { from: 0.78; to: 1; duration: 900; easing.type: Easing.InOutQuad }
        }

        Row {
            id: updateRow
            anchors.centerIn: parent
            spacing: 7
            Text {
                text: "\uE896"
                font.family: Theme.iconFont
                font.pixelSize: 12
                color: Theme.text
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                id: updateLabel
                text: updateManager.buttonText
                color: Theme.text
                font.pixelSize: Theme.fsCaption + 1
                font.weight: Font.DemiBold
                anchors.verticalCenter: parent.verticalCenter
            }
        }
        HoverHandler { id: updateHover; cursorShape: Qt.PointingHandCursor }
        MouseArea { id: updateMouse; anchors.fill: parent; onClicked: updateManager.startUpdate() }
        Accessible.role: Accessible.Button
        Accessible.name: "Instalar atualização " + updateManager.latestVersion
        Accessible.onPressAction: updateManager.startUpdate()
    }

    Row {
        id: windowButtons
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2

        WindowButton { glyph: "\uE921"; onClicked: if (root.window) root.window.showMinimized() }
        WindowButton { glyph: "\uE922"; onClicked: root.toggleMaximize() }
        WindowButton {
            glyph: "\uE8BB"
            hoverColor: Theme.danger
            onClicked: if (root.window) root.window.close()
        }
    }
}
