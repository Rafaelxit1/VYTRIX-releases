import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import Vytrix.UI

// Restauro (separador de Manutenção): tudo o que o VYTRIX alterou, com reversão individual ou total.
Item {
    id: root

    property bool confirmAll: false

    ColumnLayout {
        anchors.fill: parent
        spacing: 16

        GlassCard {
            Layout.fillWidth: true
            Layout.preferredHeight: confirmAll ? 150 : 110
            Behavior on Layout.preferredHeight { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
            hoverable: false

            ColumnLayout {
                anchors.fill: parent
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 18
                    Column {
                        Layout.fillWidth: true
                        spacing: 4
                        Text {
                            text: tweaks.activeCount + (tweaks.activeCount === 1 ? " alteração ativa" : " alterações ativas")
                            font.pixelSize: 22
                            font.weight: Font.DemiBold
                            color: Theme.text
                        }
                        Text {
                            width: parent.width
                            text: tweaks.driftCount > 0
                                  ? tweaks.driftCount + " foram modificadas por outro programa ou pelo Windows"
                                  : "Nada foi alterado fora do VYTRIX"
                            wrapMode: Text.WordWrap
                            font.pixelSize: 13
                            color: tweaks.driftCount > 0 ? Theme.warning : Theme.textDim
                        }
                    }
                    GlassButton {
                        text: "Reverter tudo"
                        danger: true
                        primary: true
                        enabled: tweaks.activeCount > 0
                        onClicked: root.confirmAll = true
                    }
                }

                RowLayout {
                    visible: root.confirmAll
                    Layout.fillWidth: true
                    spacing: 10
                    Text {
                        Layout.fillWidth: true
                        text: "Repor TODOS os valores originais?"
                        font.pixelSize: 13
                        color: Theme.text
                    }
                    GlassButton { text: "Sim, reverter"; primary: true; danger: true
                        onClicked: { root.confirmAll = false; tweaks.revertAll() } }
                    GlassButton { text: "Cancelar"; onClicked: root.confirmAll = false }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 16

            // Alterações ativas
            GlassCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                hoverable: false

                Column {
                    anchors.fill: parent
                    spacing: 12
                    Text { text: "Ativas agora"; font.pixelSize: 15; font.weight: Font.DemiBold; color: Theme.text }

                    Text {
                        visible: restoreView.count === 0
                        width: parent.width
                        text: "Ainda não ativaste nenhum tweak. Quando o fizeres, aparece aqui e podes reverter com um clique."
                        wrapMode: Text.WordWrap
                        font.pixelSize: 13
                        color: Theme.textDim
                    }

                    ListView {
                        width: parent.width
                        height: parent.height - 32
                        clip: true
                        spacing: 8
                        interactive: true
                        boundsBehavior: Flickable.StopAtBounds
                        flickableDirection: Flickable.VerticalFlick
                        Controls.ScrollBar.vertical: GlassScrollBar { }
                        model: restoreView

                        delegate: Rectangle {
                            id: row
                            required property string tweakId
                            required property string title
                            required property string risk
                            required property string tweakState

                            width: ListView.view.width
                            height: 52
                            radius: 12
                            color: Theme.chip

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 10
                                spacing: 10
                                Text {
                                    Layout.fillWidth: true
                                    text: row.title
                                    elide: Text.ElideRight
                                    font.pixelSize: 13
                                    color: Theme.text
                                }
                                RiskChip { risk: row.risk }
                                RiskChip {
                                    visible: row.tweakState === "drift"
                                    customText: "Alterado"
                                    customColor: Theme.warning
                                }
                                GlassButton { text: "Reverter"; onClicked: tweaks.toggleId(row.tweakId, false) }
                            }
                        }
                    }
                }
            }

            // Histórico
            GlassCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                hoverable: false

                Column {
                    anchors.fill: parent
                    spacing: 12
                    Text { text: "Histórico"; font.pixelSize: 15; font.weight: Font.DemiBold; color: Theme.text }

                    Text {
                        visible: tweaks.history.length === 0
                        width: parent.width
                        text: "Sem registos ainda."
                        font.pixelSize: 13
                        color: Theme.textDim
                    }

                    ListView {
                        width: parent.width
                        height: parent.height - 32
                        clip: true
                        spacing: 6
                        interactive: true
                        boundsBehavior: Flickable.StopAtBounds
                        flickableDirection: Flickable.VerticalFlick
                        Controls.ScrollBar.vertical: GlassScrollBar { }
                        model: tweaks.history

                        delegate: Item {
                            id: h
                            required property var modelData
                            width: ListView.view.width
                            height: 38

                            Row {
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 10
                                Text {
                                    text: h.modelData.when
                                    font.pixelSize: 11
                                    color: Theme.textDim
                                    width: 78
                                }
                                Text {
                                    text: (h.modelData.ok ? "" : "✕ ") + h.modelData.action
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                    color: h.modelData.ok ? Theme.success : Theme.danger
                                    width: 78
                                }
                                Text {
                                    text: h.modelData.title
                                    font.pixelSize: 12
                                    color: Theme.text
                                    elide: Text.ElideRight
                                    width: h.width - 78 - 78 - 20
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
