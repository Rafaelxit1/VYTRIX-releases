import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import Vytrix.UI

PageBase {
    id: root

    title: "Tweaks"
    subtitle: tweaks.activeCount + (tweaks.activeCount === 1 ? " ativo" : " ativos") + " · tudo é reversível com um clique"

    property string selected: ""   // "" = todas
    property string selectedImpact: ""
    property string viewMode: "grid"
    property string selectedRisk: ""
    property string selectedEvidence: ""

    function focusTweakSearch(title) {
        selected = ""
        selectedImpact = ""
        selectedRisk = ""
        selectedEvidence = ""
        tweakView.category = ""
        tweakView.impact = ""
        tweakView.riskFilter = ""
        tweakView.evidenceFilter = ""
        find.text = title
        viewMode = "list"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 14

        // Aviso: alguns tweaks precisam de administrador
        GlassCard {
            Layout.fillWidth: true
            Layout.preferredHeight: 64
            visible: !core.isAdmin
            padding: 14
            hoverable: false

            RowLayout {
                anchors.fill: parent
                spacing: 14
                Text {
                    Layout.fillWidth: true
                    text: "Estás sem privilégios de administrador. Os tweaks do utilizador funcionam; os do sistema (etiqueta “Administrador”) precisam de reiniciar com permissão."
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    color: Theme.textDim
                }
                GlassButton {
                    text: "Reiniciar como administrador"
                    primary: true
                    onClicked: core.restartAsAdmin()
                }
            }
        }

        // Pesquisa
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            radius: 20
            color: Theme.chip
            border.width: 1
            border.color: find.activeFocus ? Theme.accent : Theme.glassBorder

            Text {
                id: lens
                anchors.left: parent.left
                anchors.leftMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                text: "\uE721"
                font.family: Theme.iconFont
                font.pixelSize: 14
                color: Theme.textDim
            }
            TextInput {
                id: find
                anchors.left: lens.right
                anchors.leftMargin: 10
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.text
                font.pixelSize: 14
                clip: true
                selectByMouse: true
                onTextChanged: tweakView.search = text

                Text {
                    visible: find.text === "" && !find.activeFocus
                    text: "Pesquisar tweaks…"
                    color: Theme.textDim
                    font.pixelSize: 14
                }
            }
        }

        // Categorias
        Flow {
            Layout.fillWidth: true
            spacing: 8

            Repeater {
                model: ["Todas"].concat(tweaks.categories)
                delegate: Rectangle {
                    id: chip
                    required property string modelData
                    readonly property bool active: (modelData === "Todas" ? "" : modelData) === root.selected

                    width: chipText.implicitWidth + 28
                    height: 32
                    radius: 16
                    color: active ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.28) : Theme.chip
                    border.width: 1
                    border.color: active ? Theme.accent : Theme.glassBorder
                    Behavior on color { ColorAnimation { duration: Theme.fast } }

                    Text {
                        id: chipText
                        anchors.centerIn: parent
                        text: chip.modelData
                        font.pixelSize: 13
                        font.weight: chip.active ? Font.DemiBold : Font.Normal
                        color: chip.active ? Theme.text : Theme.textDim
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.selected = chip.modelData === "Todas" ? "" : chip.modelData
                            tweakView.category = root.selected
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.sp4
            Segmented {
                current: root.selectedRisk
                options: [{ v: "", t: "Todos" }, { v: "safe", t: "Seguros" }, { v: "medium", t: "Médios" }, { v: "expert", t: "Expert" }]
                onPicked: (v) => { root.selectedRisk = v; tweakView.riskFilter = v }
            }
            Item { Layout.fillWidth: true }
            Text {
                text: tweakView.count + (tweakView.count === 1 ? " tweak" : " tweaks")
                color: Theme.textDim
                font.pixelSize: Theme.fsBody - 1
            }
        }

        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            Controls.ScrollBar.vertical: GlassScrollBar { }
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff

            Column {
                width: parent.width
                Flow {
                    id: tweakFlow
                    width: parent.width
                    height: childrenRect.height
                    spacing: 12

                    Repeater {
                        model: tweakView
                        delegate: TweakCard {
                            width: root.viewMode === "grid" && tweakFlow.width >= 700
                                   ? (tweakFlow.width - 12) / 2 : tweakFlow.width
                            tweakId: model.tweakId
                            title: model.title
                            description: model.description
                            note: model.note
                            risk: model.risk
                            tweakState: model.tweakState
                            reboot: model.reboot
                            needsAdmin: model.needsAdmin
                            lastError: model.lastError
                            evidence: model.evidence
                            impacts: model.impacts
                        }
                    }
                }
            }
        }
    }
}
