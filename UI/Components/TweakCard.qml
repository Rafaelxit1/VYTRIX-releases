import QtQuick
import QtQuick.Layouts
import Vytrix.UI

// Cartão de um tweak: título, risco, descrição honesta, toggle, detalhes (antes → depois).
GlassCard {
    id: card

    property string tweakId: ""
    property string title: ""
    property string description: ""
    property string note: ""
    property string risk: "safe"
    property string tweakState: "off"     // "off" | "on" | "drift"
    property bool reboot: false
    property bool needsAdmin: false
    property string lastError: ""
    property string evidence: "C"
    property var impacts: []

    property bool open: false
    property bool confirming: false
    property string detailsText: ""

    padding: 16
    height: col.implicitHeight + padding * 2
    Behavior on height { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }

    readonly property var impactNames: ({ fps: "FPS", frametime: "Frametime", latency: "Latência", input: "Input",
                                          boot: "Arranque", disk: "Disco", privacy: "Privacidade", battery: "Bateria", visual: "Visual" })
    readonly property var evidenceNames: ({ A: "Medido", B: "Documentado", C: "Comunidade" })

    function toggleRequested(wanted) {
        // Expert pede sempre confirmação; risco médio pede se estiver ligado nas Settings.
        if (wanted && (card.risk === "expert" || (card.risk === "medium" && appSettings.confirmRisky))) {
            card.confirming = true
            return
        }
        tweaks.toggleId(card.tweakId, wanted)
    }

    ColumnLayout {
        id: col
        width: parent.width
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    Layout.fillWidth: true
                    text: card.title
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.fsSection
                    font.weight: Font.DemiBold
                    color: Theme.text
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    RiskChip { risk: card.risk }
                    RiskChip {
                        customText: "Evidência: " + (card.evidenceNames[card.evidence] || card.evidence)
                        customColor: card.evidence === "A" ? Theme.success : (card.evidence === "B" ? Theme.accent : Theme.textDim)
                    }
                    RiskChip {
                        visible: card.reboot
                        customText: "Pede reinício / novo login"
                        customColor: Theme.accent
                    }
                    RiskChip {
                        visible: card.needsAdmin
                        customText: "Administrador"
                        customColor: "#a78bfa"
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: card.description
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.fsBody
                    color: Theme.textDim
                }

                Text {
                    Layout.fillWidth: true
                    visible: card.impacts && card.impacts.length > 0
                    text: "Impacto: " + card.impacts.map(function (i) { return card.impactNames[i] || i }).join(" · ")
                    font.pixelSize: Theme.fsCaption
                    color: Theme.textDim
                    opacity: 0.85
                }
            }

            GlassToggle {
                Layout.alignment: Qt.AlignTop
                status: card.tweakState === "off" ? "off" : "on"
                onToggleRequested: (wanted) => card.toggleRequested(wanted)
            }
        }

        // Efeito esperado / avisos honestos
        Text {
            Layout.fillWidth: true
            visible: card.note !== ""
            text: "ℹ  " + card.note
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.fsCaption + 1
            color: card.risk === "expert" ? Theme.danger : Theme.textDim
        }

        // Alguma coisa mudou os valores depois de ativares
        Rectangle {
            Layout.fillWidth: true
            visible: card.tweakState === "drift"
            implicitHeight: driftRow.implicitHeight + 20
            radius: Theme.radius
            color: Qt.rgba(Theme.warning.r, Theme.warning.g, Theme.warning.b, 0.14)
            border.width: 1
            border.color: Qt.rgba(Theme.warning.r, Theme.warning.g, Theme.warning.b, 0.5)

            RowLayout {
                id: driftRow
                anchors.fill: parent
                anchors.margins: 10
                spacing: 12
                Text {
                    Layout.fillWidth: true
                    text: "⚠  O Windows (ou outro programa) alterou estes valores depois de ativares."
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.fsCaption + 1
                    color: Theme.warning
                }
                GlassButton { text: "Reaplicar"; primary: true; onClicked: tweaks.fixDriftId(card.tweakId) }
            }
        }

        // Confirmação para tweaks de risco
        Rectangle {
            Layout.fillWidth: true
            visible: card.confirming
            implicitHeight: confirmCol.implicitHeight + 24
            radius: Theme.radius
            color: Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.12)
            border.width: 1
            border.color: Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.5)

            ColumnLayout {
                id: confirmCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10
                Text {
                    Layout.fillWidth: true
                    text: card.risk === "expert"
                          ? "Esta opção reduz a segurança do Windows. Podes desligá-la a qualquer momento para repor o valor original. Queres mesmo ativar?"
                          : "O efeito deste ajuste depende do teu PC. Podes desligá-lo a qualquer momento para repor o valor original. Ativar?"
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.fsBody
                    color: Theme.text
                }
                RowLayout {
                    spacing: 8
                    GlassButton {
                        text: "Sim, ativar"
                        primary: true
                        danger: card.risk === "expert"
                        onClicked: { card.confirming = false; tweaks.toggleId(card.tweakId, true) }
                    }
                    GlassButton { text: "Cancelar"; onClicked: card.confirming = false }
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: card.lastError !== ""
            text: "✕  " + card.lastError
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.fsCaption + 1
            color: Theme.danger
        }

        // Detalhes: o que muda no registo (antes → depois)
        Text {
            text: card.open ? "Esconder detalhes ▴" : "Ver detalhes ▾"
            font.pixelSize: Theme.fsCaption + 1
            color: Theme.accent
            MouseArea {
                anchors.fill: parent
                preventStealing: false
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    card.open = !card.open
                    if (card.open) card.detailsText = tweaks.detailsId(card.tweakId)
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            visible: card.open
            implicitHeight: detailsLabel.implicitHeight + 20
            radius: Theme.radius
            color: Theme.chip
            Text {
                id: detailsLabel
                anchors.fill: parent
                anchors.margins: 10
                text: card.detailsText
                wrapMode: Text.WrapAnywhere
                font.family: "Consolas"
                font.pixelSize: 11
                color: Theme.textDim
            }
        }
    }
}
