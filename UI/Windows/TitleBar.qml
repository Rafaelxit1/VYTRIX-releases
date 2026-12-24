import QtQuick
import QtQuick.Window
import Vytrix.UI

Item {
    id: root

    property Window window
    signal searchRequested()

    implicitHeight: 48

    function toggleMaximize() {
        if (!window) return
        window.visibility = (window.visibility === Window.Maximized) ? Window.Windowed : Window.Maximized
    }

    DragHandler {
        target: null
        onActiveChanged: if (active && root.window) root.window.startSystemMove()
    }
    TapHandler { onDoubleTapped: root.toggleMaximize() }

    Row {
        anchors.left: parent.left
        anchors.leftMargin: Theme.pageMargin
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10

        Text {
            text: "VYTRIX"
            font.pixelSize: Theme.fsBody
            font.weight: Font.Bold
            font.letterSpacing: 2.5
            color: Theme.textDim
            anchors.verticalCenter: parent.verticalCenter
        }
        Rectangle {
            width: 148
            height: 30
            radius: 10
            color: Theme.chip
            border.width: 1
            border.color: Theme.glassBorder
            anchors.verticalCenter: parent.verticalCenter
            Row {
                anchors.centerIn: parent
                spacing: 7
                Text { text: ""; font.family: Theme.iconFont; font.pixelSize: 11; color: Theme.textDim }
                Text { text: "Pesquisar"; font.pixelSize: Theme.fsCaption; color: Theme.textDim }
                Text { text: "Ctrl K"; font.pixelSize: Theme.fsEyebrow; color: Theme.text; font.weight: Font.DemiBold }
            }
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
        height: 30
        width: updateLabel.implicitWidth + 28
        radius: 10
        color: updateMouse.pressed ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.55)
               : (updateHover.hovered ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.42)
                                      : Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.28))
        border.width: 1
        border.color: updateHover.hovered ? Theme.glassBorderHot : Theme.accent
        scale: updateMouse.pressed ? 0.97 : 1
        Behavior on color { ColorAnimation { duration: Theme.fast } }
        Behavior on scale { NumberAnimation { duration: Theme.pressMs; easing.type: Theme.easeOut } }

        Text {
            id: updateLabel
            anchors.centerIn: parent
            text: updateManager.buttonText
            color: Theme.text
            font.pixelSize: Theme.fsCaption + 1
            font.weight: Font.DemiBold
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
