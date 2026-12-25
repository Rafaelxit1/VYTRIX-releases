import QtQuick
import Vytrix.UI

// Gráfico de RTT. Valores < 0 = sem resposta: aparecem como marcas vermelhas, nunca como 0 ms.
Canvas {
    id: root

    property var values: []
    property var values2: []
    property color lineColor: Theme.accent
    property color lineColor2: Theme.success
    property string unit: "ms"
    property string emptyText: "Sem medições ainda"

    onValuesChanged: requestPaint()
    onValues2Changed: requestPaint()
    onLineColorChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    Component.onCompleted: requestPaint()

    function drawSeries(ctx, arr, color, left, right, top, bottom, maxV, n) {
        var step = n > 1 ? (right - left) / (n - 1) : 0
        ctx.beginPath()
        var pen = false
        for (var i = 0; i < arr.length; ++i) {
            var v = Number(arr[i])
            var x = left + (n - arr.length + i) * step
            if (!(v >= 0)) { pen = false; continue }
            var y = bottom - (v / maxV) * (bottom - top)
            if (!pen) { ctx.moveTo(x, y); pen = true } else ctx.lineTo(x, y)
        }
        ctx.lineWidth = 2
        ctx.lineJoin = "round"
        ctx.strokeStyle = color
        ctx.stroke()
        // pontos isolados (vizinhos sem resposta) ficam visíveis
        ctx.fillStyle = color
        for (var j = 0; j < arr.length; ++j) {
            var w = Number(arr[j])
            if (!(w >= 0)) continue
            var prevBad = j === 0 || !(Number(arr[j - 1]) >= 0)
            var nextBad = j === arr.length - 1 || !(Number(arr[j + 1]) >= 0)
            if (prevBad && nextBad) {
                var px = left + (n - arr.length + j) * step
                ctx.beginPath(); ctx.arc(px, bottom - (w / maxV) * (bottom - top), 2.5, 0, 6.283); ctx.fill()
            }
        }
    }

    onPaint: {
        var ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        var a = values || [], b = values2 || []
        var n = Math.max(a.length, b.length)
        if (n < 1 || width < 40 || height < 40) {
            ctx.fillStyle = Theme.textDim
            ctx.font = "12px sans-serif"
            ctx.textAlign = "center"
            ctx.fillText(emptyText, width / 2, height / 2)
            return
        }
        var maxV = 10
        for (var i = 0; i < a.length; ++i) maxV = Math.max(maxV, Number(a[i]))
        for (var k = 0; k < b.length; ++k) maxV = Math.max(maxV, Number(b[k]))
        maxV *= 1.15
        var left = 38, right = width - 6, top = 8, bottom = height - 16
        ctx.strokeStyle = Theme.dark ? "rgba(255,255,255,0.08)" : "rgba(0,0,0,0.08)"
        ctx.lineWidth = 1
        ctx.fillStyle = Theme.textDim
        ctx.font = "10px sans-serif"
        ctx.textAlign = "right"
        for (var g = 0; g <= 2; ++g) {
            var gy = bottom - g * (bottom - top) / 2
            ctx.beginPath(); ctx.moveTo(left, gy); ctx.lineTo(right, gy); ctx.stroke()
            ctx.fillText((maxV * g / 2).toFixed(0) + " " + unit, left - 4, gy + 3)
        }
        drawSeries(ctx, b, lineColor2, left, right, top, bottom, maxV, n)
        drawSeries(ctx, a, lineColor, left, right, top, bottom, maxV, n)
        // marcas de "sem resposta ICMP"
        var step = n > 1 ? (right - left) / (n - 1) : 0
        ctx.strokeStyle = Theme.danger
        ctx.lineWidth = 2
        for (var m = 0; m < a.length; ++m) {
            if (Number(a[m]) >= 0) continue
            var tx = left + (n - a.length + m) * step
            ctx.beginPath(); ctx.moveTo(tx, bottom - 10); ctx.lineTo(tx, bottom); ctx.stroke()
        }
    }
}
