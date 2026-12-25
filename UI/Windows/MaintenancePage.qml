import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

PageBase {
    id: root
    title: "Manutenção"
    subtitle: "Limpeza, arranque, restauro das alterações e desinstalação"
    property string section: "cleaner"
    property var selectedTargets: []
    property string focusedCategory: ""
    property var focusedItem: null
    property bool confirmClean: false
    property bool confirmDism: false
    property bool confirmUninstall: false
    readonly property var sectionOptions: [
        {
            v: "cleaner",
            t: "Limpeza"
        },
        {
            v: "startup",
            t: "Arranque"
        },
        {
            v: "restore",
            t: "Restauro"
        },
        {
            v: "uninstall",
            t: "Desinstalar"
        }
    ]
    function isSelected(id) {
        return selectedTargets.indexOf(id) >= 0;
    }
    function setSelected(id, enabled) {
        var next = selectedTargets.slice(0);
        var index = next.indexOf(id);
        if (enabled && index < 0)
            next.push(id);
        if (!enabled && index >= 0)
            next.splice(index, 1);
        selectedTargets = next;
    }
    function formatBytes(value) {
        var bytes = Number(value || 0);
        if (bytes < 1024)
            return bytes + " B";
        if (bytes < 1024 * 1024)
            return (bytes / 1024).toFixed(1) + " KB";
        if (bytes < 1024 * 1024 * 1024)
            return (bytes / (1024 * 1024)).toFixed(1) + " MB";
        return (bytes / (1024 * 1024 * 1024)).toFixed(2) + " GB";
    }
    Component.onCompleted: {
        cleanerManager.scan();
        startupManager.refresh();
    }
    Connections {
        target: cleanerManager
        function onOperationFinished(success, title, message) {
            root.confirmClean = false;
            root.confirmDism = false;
            root.selectedTargets = [];
        }
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.sp3
        Segmented {
            options: root.sectionOptions
            current: root.section
            onPicked: value => {
                root.section = value;
                if (value === "startup")
                    startupManager.refresh();
                if (value === "cleaner")
                    cleanerManager.scan();
            }
        }
        RestoreCenterPage {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.section === "restore"
        }
        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.section !== "restore"
            clip: true
            contentWidth: availableWidth
            Controls.ScrollBar.vertical: GlassScrollBar {}
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
            ColumnLayout {
                width: parent.width - 12
                spacing: Theme.gap
                GlassCard {
                    visible: root.section === "cleaner"
                    Layout.fillWidth: true
                    Layout.preferredHeight: cleanerColumn.implicitHeight + 34
                    hoverable: false
                    ColumnLayout {
                        id: cleanerColumn
                        anchors.fill: parent
                        spacing: 10
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "Pré-visualização da limpeza"
                                color: Theme.text
                                font.pixelSize: 17
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }
                            GlassButton {
                                text: "Analisar novamente"
                                enabled: !cleanerManager.busy && !cleanerManager.dismBusy
                                onClicked: {
                                    root.selectedTargets = [];
                                    cleanerManager.scan();
                                }
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: cleanerManager.status
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: cleanerManager.totalFiles + " ficheiro(s) elegível(eis)"
                                color: Theme.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                            Text {
                                text: root.formatBytes(cleanerManager.totalBytes) + " estimados"
                                color: Theme.accent
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                        }
                        GridLayout {
                            Layout.fillWidth: true
                            columns: width >= 640 ? 2 : 1
                            columnSpacing: 10
                            rowSpacing: 10
                            Repeater {
                                model: cleanerManager.categories
                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 118
                                    radius: Theme.radius
                                    color: root.focusedCategory === modelData.id ? Theme.panelRaised : Theme.chip
                                    border.width: 1
                                    border.color: root.focusedCategory === modelData.id ? Theme.accent : Theme.glassBorder
                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 12
                                        spacing: 6
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Text {
                                                Layout.fillWidth: true
                                                text: modelData.title
                                                color: Theme.text
                                                font.pixelSize: 13
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                text: root.isSelected(modelData.id) ? "Selecionado" : (modelData.files > 0 ? root.formatBytes(modelData.bytes) : "Vazio")
                                                color: root.isSelected(modelData.id) ? Theme.success : Theme.textDim
                                                font.pixelSize: 11
                                            }
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData.description
                                            color: Theme.textDim
                                            font.pixelSize: 11
                                            wrapMode: Text.WordWrap
                                            maximumLineCount: 2
                                            elide: Text.ElideRight
                                        }
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Text {
                                                text: modelData.files + " ficheiro(s)"
                                                color: Theme.textDim
                                                font.pixelSize: 11
                                            }
                                            Item {
                                                Layout.fillWidth: true
                                            }
                                            GlassButton {
                                                text: root.isSelected(modelData.id) ? "Retirar" : "Executar"
                                                primary: !root.isSelected(modelData.id)
                                                enabled: modelData.available && !modelData.blocked && modelData.complete && modelData.files > 0 && !cleanerManager.busy && !cleanerManager.dismBusy
                                                onClicked: {
                                                    root.focusedCategory = modelData.id;
                                                    root.focusedItem = modelData;
                                                    root.setSelected(modelData.id, !root.isSelected(modelData.id));
                                                }
                                            }
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        z: -1
                                        preventStealing: false
                                        onClicked: {
                                            root.focusedCategory = modelData.id;
                                            root.focusedItem = modelData;
                                        }
                                    }
                                }
                            }
                        }
                        GlassCard {
                            Layout.fillWidth: true
                            Layout.preferredHeight: root.focusedItem ? 120 : 72
                            hoverable: false
                            visible: true
                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 4
                                Text {
                                    text: root.focusedItem ? root.focusedItem.title : "Seleciona uma categoria"
                                    color: Theme.text
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    color: Theme.textDim
                                    font.pixelSize: 12
                                    text: root.focusedItem ? (root.focusedItem.description + (root.focusedItem.warning ? " " + root.focusedItem.warning : "")) : "O painel explica o que a limpeza faz e quando deve ser executada. Nada é apagado até confirmares."
                                }
                                Text {
                                    visible: root.focusedItem
                                    text: "Quando executar: depois de pré-visualizar o espaço e confirmares as categorias selecionadas."
                                    color: Theme.textDim
                                    font.pixelSize: 11
                                }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            GlassButton {
                                text: root.confirmClean ? "Confirmar limpeza" : "Limpar categorias selecionadas"
                                primary: true
                                danger: true
                                enabled: root.selectedTargets.length > 0 && !cleanerManager.busy && !cleanerManager.dismBusy
                                onClicked: {
                                    if (!root.confirmClean)
                                        root.confirmClean = true;
                                    else
                                        cleanerManager.cleanSelected(root.selectedTargets);
                                }
                            }
                            GlassButton {
                                visible: root.confirmClean
                                text: "Cancelar"
                                onClicked: root.confirmClean = false
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                            Text {
                                text: cleanerManager.busy ? "A trabalhar…" : "Pré-visualização · sem eliminação automática"
                                color: Theme.textDim
                                font.pixelSize: 11
                            }
                        }
                    }
                }
                GlassCard {
                    visible: root.section === "cleaner"
                    Layout.fillWidth: true
                    Layout.preferredHeight: dismColumn.implicitHeight + 34
                    hoverable: false
                    ColumnLayout {
                        id: dismColumn
                        anchors.fill: parent
                        spacing: 8
                        Text {
                            text: "Armazenamento de componentes do Windows"
                            color: Theme.text
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: "O VYTRIX usa o DISM oficial para analisar ou iniciar a limpeza suportada do Component Store. Nunca apaga manualmente WinSxS e nunca usa /ResetBase."
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            GlassButton {
                                text: "Analisar Component Store"
                                enabled: !cleanerManager.busy && !cleanerManager.dismBusy
                                onClicked: cleanerManager.analyzeComponentStore()
                            }
                            GlassButton {
                                text: root.confirmDism ? "Confirmar limpeza DISM" : "Iniciar limpeza DISM"
                                primary: true
                                enabled: cleanerManager.isAdmin && !cleanerManager.busy && !cleanerManager.dismBusy
                                onClicked: {
                                    if (!root.confirmDism)
                                        root.confirmDism = true;
                                    else {
                                        root.confirmDism = false;
                                        cleanerManager.startComponentCleanup();
                                    }
                                }
                            }
                            GlassButton {
                                visible: root.confirmDism
                                text: "Cancelar"
                                onClicked: root.confirmDism = false
                            }
                            GlassButton {
                                text: "Sensor de armazenamento"
                                onClicked: cleanerManager.openStorageSense()
                            }
                        }
                        Text {
                            visible: !cleanerManager.isAdmin
                            text: "A limpeza do Component Store requer executar o VYTRIX como administrador."
                            color: Theme.warning
                            font.pixelSize: 11
                        }
                        Text {
                            text: cleanerManager.dismOutput
                            visible: cleanerManager.dismOutput.length > 0
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
                GlassCard {
                    visible: root.section === "startup"
                    Layout.fillWidth: true
                    Layout.preferredHeight: startupColumn.implicitHeight + 34
                    hoverable: false
                    ColumnLayout {
                        id: startupColumn
                        anchors.fill: parent
                        spacing: 10
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "Programas de arranque"
                                color: Theme.text
                                font.pixelSize: 17
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }
                            GlassButton {
                                text: "Atualizar"
                                onClicked: startupManager.refresh()
                            }
                        }
                        Text {
                            text: startupManager.status + (startupManager.stateReady ? "" : " · " + startupManager.stateError)
                            color: startupManager.stateReady ? Theme.textDim : Theme.warning
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Repeater {
                            model: startupManager.entries
                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: itemColumn.implicitHeight + 18
                                radius: 12
                                color: Theme.chip
                                border.width: 1
                                border.color: Theme.glassBorder
                                ColumnLayout {
                                    id: itemColumn
                                    anchors.fill: parent
                                    anchors.margins: 9
                                    spacing: 5
                                    RowLayout {
                                        Layout.fillWidth: true
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2
                                            Text {
                                                text: modelData.name
                                                color: Theme.text
                                                font.pixelSize: 12
                                                font.weight: Font.DemiBold
                                                wrapMode: Text.WordWrap
                                                Layout.fillWidth: true
                                            }
                                            Text {
                                                text: modelData.source + " · " + modelData.scope + " · " + modelData.impact
                                                color: Theme.textDim
                                                font.pixelSize: 11
                                                wrapMode: Text.WordWrap
                                                Layout.fillWidth: true
                                            }
                                        }
                                        GlassToggle {
                                            status: modelData.enabled ? "on" : "off"
                                            enabled: modelData.editable && startupManager.stateReady
                                            onToggleRequested: wanted => startupManager.setEntryEnabled(modelData.id, wanted)
                                        }
                                    }
                                    Text {
                                        text: modelData.command
                                        color: Theme.textDim
                                        font.pixelSize: 11
                                        wrapMode: Text.WrapAnywhere
                                        Layout.fillWidth: true
                                        maximumLineCount: 2
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        visible: !modelData.editable
                                        text: "Só de leitura — entradas de sistema e RunOnce não são alteradas."
                                        color: Theme.textDim
                                        font.pixelSize: 11
                                    }
                                }
                            }
                        }
                        Text {
                            visible: startupManager.entries.length === 0
                            text: "Não foram encontradas entradas nas origens suportadas."
                            color: Theme.textDim
                            font.pixelSize: 11
                        }
                    }
                }
                GlassCard {
                    visible: root.section === "uninstall"
                    Layout.fillWidth: true
                    Layout.preferredHeight: uninstallColumn.implicitHeight + 34
                    hoverable: false
                    ColumnLayout {
                        id: uninstallColumn
                        anchors.fill: parent
                        spacing: 10
                        Text {
                            text: "Desinstalar VYTRIX"
                            color: Theme.text
                            font.pixelSize: 18
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: "Antes de remover a aplicação, o VYTRIX tenta restaurar os tweaks, DNS e rede, plano de energia, Game Agent e entradas de arranque. O instalador pede depois ao serviço SYSTEM para restaurar o seu próprio ledger e só remove os binários se a recuperação terminar com sucesso."
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Text {
                            text: "Os relatórios e ficheiros pessoais guardados em AppData não são apagados automaticamente. Se existir algum snapshot que não possa ser restaurado, o processo será bloqueado e o snapshot ficará guardado."
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            GlassButton {
                                text: root.confirmUninstall ? "Confirmar e iniciar desinstalador" : "Preparar desinstalação"
                                primary: true
                                danger: true
                                enabled: !maintenanceManager.restoring
                                onClicked: {
                                    if (!root.confirmUninstall)
                                        root.confirmUninstall = true;
                                    else {
                                        root.confirmUninstall = false;
                                        maintenanceManager.prepareAndLaunchUninstaller();
                                    }
                                }
                            }
                            GlassButton {
                                visible: root.confirmUninstall
                                text: "Cancelar"
                                onClicked: root.confirmUninstall = false
                            }
                            Text {
                                visible: maintenanceManager.restoring
                                text: "A restaurar alterações…"
                                color: Theme.warning
                                font.pixelSize: 11
                            }
                        }
                        Text {
                            text: maintenanceManager.status
                            color: Theme.textDim
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
            }
        }
    }
}
