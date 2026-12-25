import QtQuick
import QtQuick.Layouts
import Vytrix.UI

// Contentor de subabas: uma barra de separadores no topo e uma página por separador.
// Uso: TabbedHub { tabs: [{ v: "a", t: "Rede" }, ...]; PageA {} PageB {} }
Item {
    id: root

    property var tabs: []
    property int index: 0
    default property alias pages: stack.data

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.sp3

        Segmented {
            visible: root.tabs.length > 1
            Layout.alignment: Qt.AlignLeft
            options: root.tabs
            current: root.tabs.length > root.index ? root.tabs[root.index].v : ""
            onPicked: (v) => {
                for (var i = 0; i < root.tabs.length; ++i)
                    if (root.tabs[i].v === v) root.index = i
            }
        }

        StackLayout {
            id: stack
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.index
        }
    }
}
