import QtQuick
import QtQuick.Layouts
import Vytrix.UI

// Pilha de notificações (canto superior direito). Cada tipo tem ícone + cor; passar o rato pausa o
// temporizador; entra e sai com animação; pode ser fechada à mão. Limite de 5 visíveis.
Item {
    id: root

    width: 372
    height: stack.height

    ListModel { id: toasts }

    Connections {
        target: notifications
        function onPosted(type, title, message) {
            // "Só erros e avisos" (Settings > Notificações)
            if (appSettings.onlyErrors && type !== "error" && type !== "warning")
                return
            // Evita duplicados seguidos com o mesmo texto
            if (toasts.count > 0) {
                var last = toasts.get(toasts.count - 1)
                if (last.kind === type && last.heading === title && last.body === message)
                    return
            }
            if (toasts.count >= 5) toasts.remove(0)
            toasts.append({ kind: type, heading: title, body: message })
        }
    }

    Column {
        id: stack
        width: parent.width
        spacing: Theme.sp3

        Repeater {
            model: toasts

            delegate: Item {
                id: card

                required property int index
                required property string kind
                required property string heading
                required property string body

                readonly property color tone: Theme.tone(kind)
                property bool leaving: false

                width: stack.width
                height: leaving ? 0 : wrap.height
                opacity: 0
                clip: false

                function dismiss() {
                    if (leaving) return
                    leaving = true
                    fadeOut.start()
                }

                Component.onCompleted: { opacity = 1; slideIn.start() }
                Behavior on opacity { NumberAnimation { duration: Theme.normal; easing.type: Theme.easeOut } }
                Behavior on height { enabled: card.leaving; NumberAnimation { duration: Theme.fast; easing.type: Theme.easeOut } }
                NumberAnimation { id: slideIn; target: shift; property: "x"; from: 28; to: 0; duration: Theme.normal; easing.type: Theme.easeOut }
                SequentialAnimation {
                    id: fadeOut
                    NumberAnimation { target: card; property: "opacity"; to: 0; duration: Theme.fast }
                    ScriptAction { script: toasts.remove(card.index) }
                }

                Timer {
                    id: life
                    interval: Math.max(1500, appSettings.toastSeconds * 1000)
                    running: !hover.hovered && !card.leaving
                    onTriggered: card.dismiss()
                }

                Item {
                    id: wrap
                    width: parent.width
                    height: plate.height
                    transform: Translate { id: shift }

                    // Base opaca: o vidro sozinho deixava ver o conteúdo da página por trás do texto
                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.radius
                        color: Theme.panelRaised
                    }

                GlassCard {
                    id: plate
                    width: parent.width
                    height: texts.implicitHeight + 2 * padding
                    hoverable: false
                    padding: Theme.sp4

                    // Faixa de cor do tipo
                    Rectangle {
                        x: -plate.padding + 1
                        y: -plate.padding + 14
                        width: 4
                        height: plate.height - 28
                        radius: 2
                        color: card.tone
                    }

                    RowLayout {
                        id: texts
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: Theme.sp3

                        Text {
                            Layout.alignment: Qt.AlignTop
                            text: Theme.toneIcon(card.kind)
                            font.family: Theme.iconFont
                            font.pixelSize: Theme.fsSection
                            color: card.tone
                            leftPadding: 4
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                Layout.fillWidth: true
                                text: card.heading
                                font.pixelSize: Theme.fsLabel
                                font.weight: Font.DemiBold
                                color: Theme.text
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: card.body !== ""
                                text: card.body
                                wrapMode: Text.WordWrap
                                maximumLineCount: 6
                                elide: Text.ElideRight
                                font.pixelSize: Theme.fsBody - 1
                                lineHeight: 1.15
                                color: Theme.textDim
                            }
                        }
                        Item {
                            Layout.alignment: Qt.AlignTop
                            implicitWidth: 24; implicitHeight: 24
                            opacity: hover.hovered ? 1 : 0.55
                            Behavior on opacity { NumberAnimation { duration: Theme.fast } }
                            Text { anchors.centerIn: parent; text: "\uE711"; font.family: Theme.iconFont; font.pixelSize: 11; color: Theme.textDim }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: card.dismiss() }
                            Accessible.role: Accessible.Button
                            Accessible.name: "Fechar notificação"
                        }
                    }
                }
                }
                HoverHandler { id: hover }
            }
        }
    }
}
