import QtQuick
import Vytrix.UI

Canvas {
    id: root

    property var samples: []
    property string sampleKey: "cpu"
    property color lineColor: Theme.accent
    property bool fillArea: true

    onSamplesChanged: requestPaint()
    onSampleKeyChanged: requestPaint()
    onLineColorChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    Component.onCompleted: requestPaint()

    function redraw() {
        requestPaint()
    }

    onPaint: {
        var ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)

        var values = []
        for (var i = 0; i < samples.length; ++i) {
            var value = Number(samples[i][sampleKey])
            if (isFinite(value) && value >= 0)
                values.push(Math.max(0, Math.min(100, value)))
        }
        if (values.length < 2 || width < 4 || height < 4)
            return

        var left = 2
        var right = width - 2
        var top = 3
        var bottom = height - 4
        var span = right - left
        var step = span / (values.length - 1)

        ctx.beginPath()
        for (var j = 0; j < values.length; ++j) {
            var x = left + j * step
            var y = bottom - (values[j] / 100.0) * (bottom - top)
            if (j === 0) ctx.moveTo(x, y)
            else ctx.lineTo(x, y)
        }

        if (fillArea) {
            ctx.lineTo(right, bottom)
            ctx.lineTo(left, bottom)
            ctx.closePath()
            ctx.globalAlpha = 0.13
            ctx.fillStyle = lineColor
            ctx.fill()
            ctx.globalAlpha = 1.0
            ctx.beginPath()
            for (var k = 0; k < values.length; ++k) {
                var px = left + k * step
                var py = bottom - (values[k] / 100.0) * (bottom - top)
                if (k === 0) ctx.moveTo(px, py)
                else ctx.lineTo(px, py)
            }
        }

        ctx.lineWidth = 2
        ctx.lineJoin = "round"
        ctx.lineCap = "round"
        ctx.strokeStyle = lineColor
        ctx.stroke()
    }
}
