import QtQuick
import QtQuick.Window

// Bordas invisíveis para redimensionar a janela sem moldura.
Item {
    id: root

    property Window window
    visible: window ? window.visibility !== Window.Maximized : false

    component Edge: Item {
        id: edge
        property int edges: 0
        property Window win
        property alias cursor: hover.cursorShape

        HoverHandler { id: hover }
        DragHandler {
            target: null
            grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.CanTakeOverFromHandlersOfDifferentType
            onActiveChanged: if (active && edge.win) edge.win.startSystemResize(edge.edges)
        }
    }

    // Lados
    Edge { edges: Qt.LeftEdge; cursor: Qt.SizeHorCursor; win: root.window
        anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.topMargin: 10; anchors.bottomMargin: 10; width: 6 }
    Edge { edges: Qt.RightEdge; cursor: Qt.SizeHorCursor; win: root.window
        anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.topMargin: 10; anchors.bottomMargin: 10; width: 6 }
    Edge { edges: Qt.TopEdge; cursor: Qt.SizeVerCursor; win: root.window
        anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 10; anchors.rightMargin: 10; height: 5 }
    Edge { edges: Qt.BottomEdge; cursor: Qt.SizeVerCursor; win: root.window
        anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 10; anchors.rightMargin: 10; height: 6 }

    // Cantos
    Edge { edges: Qt.TopEdge | Qt.LeftEdge; cursor: Qt.SizeFDiagCursor; win: root.window
        anchors.left: parent.left; anchors.top: parent.top; width: 10; height: 10 }
    Edge { edges: Qt.TopEdge | Qt.RightEdge; cursor: Qt.SizeBDiagCursor; win: root.window
        anchors.right: parent.right; anchors.top: parent.top; width: 10; height: 10 }
    Edge { edges: Qt.BottomEdge | Qt.LeftEdge; cursor: Qt.SizeBDiagCursor; win: root.window
        anchors.left: parent.left; anchors.bottom: parent.bottom; width: 10; height: 10 }
    Edge { edges: Qt.BottomEdge | Qt.RightEdge; cursor: Qt.SizeFDiagCursor; win: root.window
        anchors.right: parent.right; anchors.bottom: parent.bottom; width: 10; height: 10 }
}
