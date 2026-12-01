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
    readonly property string zone: isNaN(value) ? "" : Units.zoneAt(zones, value)

    onValueChanged: canvas.requestPaint()
    onMinChanged: canvas.requestPaint()
    onAccentChanged: canvas.requestPaint()

    // Canvases paint once with the colours of that moment: repaint on a theme change.
    Connections {
        target: theme
        function onChanged() { canvas.requestPaint() }
    }

    Canvas {
        id: canvas
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const size = Math.min(width, height)
            const cx = width / 2, cy = height / 2 + size * 0.04, r = size / 2 - 6
            const rad = a => a * Math.PI / 180
            const angle = v => meter.startAngle + meter.sweep * Math.min(1, Math.max(0, (v - meter.min) / (meter.max - meter.min)))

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

            if (!isNaN(meter.value)) {
                const a = rad(angle(meter.value))
                ctx.strokeStyle = meter.zone === "danger" || meter.zone === "warn" || meter.zone === "cold"
                                  ? Units.zoneColor(meter.zone, theme) : meter.accent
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
        text: isNaN(meter.value) ? "––" : meter.value.toLocaleString(Qt.locale(), 'f', meter.decimals) + " " + meter.unit
        color: meter.zone === "danger" ? theme.danger : theme.text
        font.pixelSize: Math.max(14, Math.round(Math.min(meter.width, meter.height) * 0.13))
        font.weight: Font.Bold
        font.features: { "tnum": 1 }
    }
}
