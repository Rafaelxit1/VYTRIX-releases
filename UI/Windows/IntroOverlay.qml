import QtQuick
import QtQuick.Effects
import Vytrix.UI

// Animação de abertura: o logótipo surge com brilho, aparece o nome e o ecrã dissolve para a app.
Item {
    id: root

    signal finished()

    readonly property bool playIntro: appSettings.animations && appSettings.introAnimation

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
    }

    // Brilho roxo por trás do logótipo
    Item {
        id: haloSource
        width: 420
        height: 420
        visible: false
        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: "#8a3dff"
        }
    }
    MultiEffect {
        id: halo
        anchors.centerIn: parent
        width: 420
        height: 420
        source: haloSource
        blurEnabled: true
        blur: 1.0
        blurMax: 64
        opacity: 0
        scale: 0.5
    }

    Image {
        id: logo
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -30
        width: 190
        height: 190
        source: "qrc:/Assets/Images/vytrix.png"
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
        opacity: 0
        scale: 0.55
    }

    Text {
        id: title
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: logo.bottom
        anchors.topMargin: 26
        text: "VYTRIX"
        font.pixelSize: 26
        font.weight: Font.Bold
        font.letterSpacing: 16
        color: Theme.text
        opacity: 0
    }

    Rectangle {
        id: barTrack
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: title.bottom
        anchors.topMargin: 22
        width: 200
        height: 3
        radius: 2
        color: Theme.chip
        opacity: 0

        Rectangle {
            id: barFill
            width: 0
            height: parent.height
            radius: 2
            color: "#a56bff"
        }
    }

    SequentialAnimation {
        id: sequence

        ParallelAnimation {
            NumberAnimation { target: logo; property: "opacity"; to: 1; duration: 450; easing.type: Easing.OutCubic }
            NumberAnimation { target: logo; property: "scale"; to: 1; duration: 750; easing.type: Easing.OutBack }
            NumberAnimation { target: halo; property: "opacity"; to: 0.6; duration: 800; easing.type: Easing.OutCubic }
            NumberAnimation { target: halo; property: "scale"; to: 1.1; duration: 1000; easing.type: Easing.OutCubic }
            SequentialAnimation {
                PauseAnimation { duration: 300 }
                ParallelAnimation {
                    NumberAnimation { target: title; property: "opacity"; to: 1; duration: 500; easing.type: Easing.OutCubic }
                    NumberAnimation { target: title; property: "font.letterSpacing"; to: 8; duration: 700; easing.type: Easing.OutCubic }
                    NumberAnimation { target: barTrack; property: "opacity"; to: 1; duration: 400 }
                }
            }
        }
        NumberAnimation { target: barFill; property: "width"; to: 200; duration: 650; easing.type: Easing.InOutCubic }
        PauseAnimation { duration: 120 }
        ParallelAnimation {
            NumberAnimation { target: logo; property: "scale"; to: 1.18; duration: 450; easing.type: Easing.InCubic }
            NumberAnimation { target: root; property: "opacity"; to: 0; duration: 450; easing.type: Easing.InOutQuad }
        }
        ScriptAction {
            script: {
                root.visible = false
                root.finished()
            }
        }
    }

    Component.onCompleted: {
        if (playIntro) {
            sequence.start()
        } else {
            visible = false
            finished()
        }
    }

    // Enquanto a animação corre, bloqueia cliques na app por trás.
    MouseArea {
        anchors.fill: parent
        enabled: root.visible
    }
}
