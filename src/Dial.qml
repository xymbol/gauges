import QtQuick
import "Units.js" as Units

// A large 240° dial with a figure in the middle: speed or rpm. Values are in display units.
Item {
    id: dial
    property double value: NaN
    property double min: 0
    property double max: 180
    property double major: 20
    property double minor: 10
    // Labels show value / labelDivisor (rpm reads 0 to 8).
    property double labelDivisor: 1
    property var zones: []
    property string unit
    property string caption
    // "linear", or "progressive": the low end spread out and the high end squeezed, so the
    // speeds read most (30, 50, 70) are far apart.
    property string curve: "linear"
    // Where a value sits on the arc, 0 to 1.
    function fraction(v) {
        const f = Math.min(1, Math.max(0, (v - min) / (max - min)))
        return curve === "progressive" ? Math.pow(f, 0.6) : f
    }
    property color accent: theme.accent
    readonly property double startAngle: 150
    readonly property double sweep: 240

    // The arc follows `value` smoothly: each new sample is reached at a steady pace over the
    // time since the one before, so the arc moves on just as the next sample comes in. The
    // number always shows the real value.
    property double shown: NaN
    property double lastSample: 0
    NumberAnimation { id: follow; target: dial; property: "shown"; easing.type: Easing.Linear }
    // The number changes at most every figureEvery ms, to the latest reading: five readings a
    // second are too many to read as digits, while the arc takes every one.
    readonly property int figureEvery: 330
    property double figure: NaN
    property double lastFigure: 0
    Timer { id: figureTimer; interval: dial.figureEvery; onTriggered: dial.showFigure() }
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

    // The scale (track, zones, ticks, labels) is drawn once; only the arc above it moves.
    function repaint() {
        face.requestPaint()
        arc.requestPaint()
    }
    onShownChanged: arc.requestPaint()
    onMinChanged: repaint()
    onMaxChanged: repaint()
    onCurveChanged: repaint()
    onZonesChanged: repaint()
    onAccentChanged: arc.requestPaint()

    // Canvases paint once with the colours of that moment: repaint on a theme change.
    Connections {
        target: theme
        function onChanged() { dial.repaint() }
    }

    readonly property real radius: Math.min(width, height) / 2 - Math.max(8, Math.min(width, height) * 0.04)
    readonly property real thickness: Math.max(6, radius * 0.065)
    function angle(v) { return startAngle + sweep * fraction(v) }

    Canvas {
        id: face
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const cx = width / 2, cy = height / 2
            const r = dial.radius
            const thick = dial.thickness
            const rad = a => a * Math.PI / 180
            const angle = dial.angle

            // Square ends, here and on the moving arc: the arc stops exactly at its value.
            ctx.lineCap = "butt"
            ctx.lineWidth = thick
            ctx.strokeStyle = theme.track
            ctx.beginPath()
            ctx.arc(cx, cy, r, rad(dial.startAngle), rad(dial.startAngle + dial.sweep))
            ctx.stroke()

            ctx.lineCap = "butt"
            for (const z of dial.zones) {
                ctx.strokeStyle = Units.zoneColor(z.kind, theme)
                ctx.globalAlpha = 0.5
                ctx.beginPath()
                ctx.arc(cx, cy, r, rad(angle(z.from)), rad(angle(z.to)))
                ctx.stroke()
            }
            ctx.globalAlpha = 1

            // Sizes scale with the dial, so labels clear the ticks on every screen.
            ctx.lineCap = "butt"
            ctx.fillStyle = theme.label
            ctx.font = Math.round(r * 0.1) + "px sans-serif"
            ctx.textAlign = "center"
            ctx.textBaseline = "middle"
            // Linear: a label every major step. Progressive: a label on any step with room for
            // it (every 10 at the low end, wider apart higher up), and never more than 20 apart
            // up to 200, 30 above, as UN Regulation 39 asks of speedometers, nor 2.5 major steps
            // on other dials.
            const progressive = dial.curve === "progressive"
            const speedLike = dial.max <= 400
            let lastLabel = -1000, lastValue = -1e9
            for (let v = dial.min; v <= dial.max + 0.001; v += dial.minor) {
                const deg = angle(v)
                const a = rad(deg)
                const roomy = deg - lastLabel >= 17 && dial.max - v >= dial.minor * 0.999
                const last = Math.abs(v - dial.max) < 0.001
                const limit = speedLike ? (v > 200 ? 30 : 20) : dial.major * 2.5
                const due = v - lastValue >= limit - 0.001 && deg - lastLabel >= 9
                const isMajor = progressive ? roomy || due || (last && deg - lastLabel >= 9)
                                            : Math.abs(v / dial.major - Math.round(v / dial.major)) < 0.001
                if (isMajor) {
                    lastLabel = deg
                    lastValue = v
                }
                const inner = r * (isMajor ? 0.84 : 0.88), outer = r * 0.92
                ctx.strokeStyle = isMajor ? theme.label : theme.track
                ctx.lineWidth = isMajor ? 3 : 2
                ctx.beginPath()
                ctx.moveTo(cx + inner * Math.cos(a), cy + inner * Math.sin(a))
                ctx.lineTo(cx + outer * Math.cos(a), cy + outer * Math.sin(a))
                ctx.stroke()
                if (isMajor) {
                    const lr = r * 0.72
                    ctx.fillText(Math.round(v / dial.labelDivisor).toString(), cx + lr * Math.cos(a), cy + lr * Math.sin(a))
                }
            }
        }
    }

    Canvas {
        id: arc
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            if (isNaN(dial.shown))
                return
            const rad = a => a * Math.PI / 180
            const kind = Units.zoneAt(dial.zones, dial.shown)
            ctx.lineWidth = dial.thickness
            ctx.lineCap = "butt"
            ctx.strokeStyle = kind === "danger" ? theme.danger : dial.accent
            ctx.beginPath()
            ctx.arc(width / 2, height / 2, dial.radius, rad(dial.startAngle), rad(dial.angle(dial.shown)))
            ctx.stroke()
        }
    }

    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -dial.height * 0.01
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: isNaN(dial.figure) ? "––" : Math.round(dial.figure).toLocaleString(Qt.locale(), 'f', 0)
            color: theme.text
            // Four digits (rpm) need a smaller figure than three.
            font.pixelSize: Math.round(Math.min(dial.width, dial.height) * (dial.max >= 1000 ? 0.17 : 0.26))
            font.weight: Font.Bold
            font.features: { "tnum": 1 }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: dial.unit
            color: dial.accent
            font.pixelSize: Math.round(Math.min(dial.width, dial.height) * 0.055)
            font.weight: Font.DemiBold
        }
    }

    Text {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: Math.min(dial.width, dial.height) * 0.08 }
        text: dial.caption
        color: theme.label
        font.pixelSize: Math.max(11, Math.round(Math.min(dial.width, dial.height) * 0.032))
    }
}
