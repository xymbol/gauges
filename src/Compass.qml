import QtQuick

// The car's heading on a rose that turns, with the course in degrees.
Item {
    id: compass
    property double course: -1
    readonly property var points: ["N", "NE", "E", "SE", "S", "SW", "W", "NW"]

    onCourseChanged: canvas.requestPaint()

    // Canvases paint once with the colours of that moment: repaint on a theme change.
    Connections {
        target: theme
        function onChanged() { canvas.requestPaint() }
    }

    Canvas {
        id: canvas
        anchors { left: parent.left; verticalCenter: parent.verticalCenter }
        width: Math.min(parent.height, parent.width * 0.55)
        height: width
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const cx = width / 2, cy = height / 2, r = width / 2 - 2
            ctx.strokeStyle = theme.track
            ctx.lineWidth = 2
            ctx.beginPath()
            ctx.arc(cx, cy, r, 0, 2 * Math.PI)
            ctx.stroke()
            const turn = compass.course < 0 ? 0 : -compass.course * Math.PI / 180
            ctx.font = Math.round(r * 0.22) + "px sans-serif"
            ctx.textAlign = "center"
            ctx.textBaseline = "middle"
            for (let i = 0; i < 4; i++) {
                const a = turn + i * Math.PI / 2 - Math.PI / 2
                ctx.fillStyle = i === 0 ? theme.accent : theme.label
                ctx.fillText(["N", "E", "S", "W"][i], cx + r * 0.72 * Math.cos(a), cy + r * 0.72 * Math.sin(a))
            }
            // The car points up.
            ctx.fillStyle = theme.text
            ctx.beginPath()
            ctx.moveTo(cx, cy - r * 0.42)
            ctx.lineTo(cx + r * 0.14, cy + r * 0.12)
            ctx.lineTo(cx - r * 0.14, cy + r * 0.12)
            ctx.closePath()
            ctx.fill()
        }
    }

    Column {
        anchors { left: canvas.right; leftMargin: 14; verticalCenter: parent.verticalCenter }
        Text {
            text: compass.course < 0 ? "––" : compass.points[Math.round(((compass.course % 360) + 360) % 360 / 45) % 8]
            color: theme.text
            font.pixelSize: Math.max(18, Math.round(compass.height * 0.26))
            font.weight: Font.Bold
        }
        Text {
            text: compass.course < 0 ? "" : Math.round(compass.course) + "°"
            color: theme.label
            font.pixelSize: 14
        }
    }
}
