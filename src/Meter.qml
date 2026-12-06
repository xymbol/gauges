import QtQuick
import "Units.js" as Units

// A round instrument with a needle over a 270° scale and coloured zones: temperatures, volts.
// Values are in display units.
Item {
    id: meter
    property double value: NaN
    property double min: 0
    property double max: 100
    property var zones: []
    property string unit
    property int decimals: 0
    property color accent: theme.accent
    readonly property double startAngle: 135
    readonly property double sweep: 270
    readonly property string zone: isNaN(figure) ? "" : Units.zoneAt(zones, figure)

    // The arc follows `value` smoothly: each new sample is reached at a steady pace over the
    // time since the one before, so the arc moves on just as the next sample comes in. The
    // number always shows the real value.
    property double shown: NaN
    property double lastSample: 0
    NumberAnimation { id: follow; target: meter; property: "shown"; easing.type: Easing.Linear }
    // The number changes at most every figureEvery ms, to the latest reading: five readings a
    // second are too many to read as digits, while the arc takes every one.
    readonly property int figureEvery: 330
    property double figure: NaN
    property double lastFigure: 0
    Timer { id: figureTimer; interval: meter.figureEvery; onTriggered: meter.showFigure() }
    function showFigure() {
        figure = value
        lastFigure = Date.now()
    }
    onValueChanged: {
        const now = Date.now()
        if (isNaN(value) || isNaN(figure) || now - lastFigure >= figureEvery) {
            figureTimer.stop()
            showFigure()
        } else if (!figureTimer.running) {
            figureTimer.interval = figureEvery - (now - lastFigure)
            figureTimer.start()
        }
        const gap = lastSample > 0 ? now - lastSample : 0
        lastSample = now
        follow.stop()
        if (isNaN(value) || isNaN(shown)) {
            shown = value
            return
        }
        follow.from = shown
        follow.to = value
        follow.duration = Math.min(1000, Math.max(150, gap))
        follow.start()
    }

    // The scale (track, zones, ticks, labels) is drawn once; only the needle above it moves.
    function repaint() {
        face.requestPaint()
        needle.requestPaint()
    }
    onShownChanged: needle.requestPaint()
    onMinChanged: repaint()
    onMaxChanged: repaint()
    onZonesChanged: repaint()
    onAccentChanged: needle.requestPaint()

    // Canvases paint once with the colours of that moment: repaint on a theme change.
    Connections {
        target: theme
        function onChanged() { meter.repaint() }
    }

    readonly property real size: Math.min(width, height)
    readonly property real radius: size / 2 - 6
    function angle(v) { return startAngle + sweep * Math.min(1, Math.max(0, (v - min) / (max - min))) }

    Canvas {
        id: face
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const cx = width / 2, cy = height / 2 + meter.size * 0.04, r = meter.radius
            const rad = a => a * Math.PI / 180
            const angle = meter.angle

            ctx.lineWidth = Math.max(4, r * 0.09)
            ctx.strokeStyle = theme.track
            ctx.beginPath()
            ctx.arc(cx, cy, r * 0.9, rad(meter.startAngle), rad(meter.startAngle + meter.sweep))
            ctx.stroke()
            for (const z of meter.zones) {
                ctx.strokeStyle = Units.zoneColor(z.kind, theme)
                ctx.beginPath()
                ctx.arc(cx, cy, r * 0.9, rad(angle(z.from)), rad(angle(z.to)))
                ctx.stroke()
            }

            ctx.fillStyle = theme.label
            ctx.font = Math.round(r * 0.15) + "px sans-serif"
            ctx.textAlign = "center"
            ctx.textBaseline = "middle"
            for (let i = 0; i <= 4; i++) {
                const v = meter.min + (meter.max - meter.min) * i / 4, a = rad(angle(v))
                ctx.strokeStyle = theme.label
                ctx.lineWidth = 2
                ctx.beginPath()
                ctx.moveTo(cx + r * 0.74 * Math.cos(a), cy + r * 0.74 * Math.sin(a))
                ctx.lineTo(cx + r * 0.8 * Math.cos(a), cy + r * 0.8 * Math.sin(a))
                ctx.stroke()
                if (i % 2 === 0)
                    // Small ranges (bar of boost) need a decimal to tell the labels apart.
                    ctx.fillText(meter.max - meter.min < 10 ? v.toFixed(1) : Math.round(v).toString(),
                                 cx + r * 0.58 * Math.cos(a), cy + r * 0.58 * Math.sin(a))
            }
        }
    }

    Canvas {
        id: needle
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            if (!isNaN(meter.shown)) {
                const cx = width / 2, cy = height / 2 + meter.size * 0.04, r = meter.radius
                const a = meter.angle(meter.shown) * Math.PI / 180
                const zone = Units.zoneAt(meter.zones, meter.shown)
                ctx.strokeStyle = zone === "danger" || zone === "warn" || zone === "cold"
                                  ? Units.zoneColor(zone, theme) : meter.accent
                ctx.lineWidth = Math.max(3, r * 0.05)
                ctx.lineCap = "round"
                ctx.beginPath()
                ctx.moveTo(cx - r * 0.12 * Math.cos(a), cy - r * 0.12 * Math.sin(a))
                ctx.lineTo(cx + r * 0.82 * Math.cos(a), cy + r * 0.82 * Math.sin(a))
                ctx.stroke()
                ctx.fillStyle = ctx.strokeStyle
                ctx.beginPath()
                ctx.arc(cx, cy, r * 0.07, 0, 2 * Math.PI)
                ctx.fill()
            }
        }
    }

    Text {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: Math.min(meter.width, meter.height) * 0.02 }
        text: isNaN(meter.figure) ? "––" : meter.figure.toLocaleString(Qt.locale(), 'f', meter.decimals) + " " + meter.unit
        color: meter.zone === "danger" ? theme.danger : theme.text
        font.pixelSize: Math.max(14, Math.round(Math.min(meter.width, meter.height) * 0.13))
        font.weight: Font.Bold
        font.features: { "tnum": 1 }
    }
}
