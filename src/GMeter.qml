import QtQuick

// Acceleration and braking up and down, turning left and right, in g, with a fading trail.
Item {
    id: root
    property var instruments: backend.instruments
    readonly property double scale: 0.6 // g at the outer ring

    Connections {
        target: root.instruments
        function onGChanged() { canvas.requestPaint() }
    }

    // Canvases paint once with the colours of that moment: repaint on a theme change.
    Connections {
        target: theme
        function onChanged() { canvas.requestPaint() }
    }

    Canvas {
        id: canvas
        anchors { left: parent.left; verticalCenter: parent.verticalCenter }
        // Leaves room for the figures beside it on narrow panels.
        width: Math.max(0, Math.min(parent.height, parent.width - 110))
        height: width
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const cx = width / 2, cy = height / 2, r = Math.min(width, height) / 2 - 2
            ctx.strokeStyle = theme.track
            ctx.lineWidth = 1
            for (const f of [1 / 3, 2 / 3, 1]) {
                ctx.beginPath()
                ctx.arc(cx, cy, r * f, 0, 2 * Math.PI)
                ctx.stroke()
            }
            ctx.beginPath()
            ctx.moveTo(cx - r, cy); ctx.lineTo(cx + r, cy)
            ctx.moveTo(cx, cy - r); ctx.lineTo(cx, cy + r)
            ctx.stroke()

            // Forward acceleration plots up, braking down; a right turn plots right.
            const at = p => [cx + Math.max(-1, Math.min(1, p.x / root.scale)) * r,
                             cy - Math.max(-1, Math.min(1, p.y / root.scale)) * r]
            const trail = root.instruments.gTrail
            for (let i = 0; i < trail.length; i++) {
                const [x, y] = at(trail[i])
                ctx.globalAlpha = 0.1 + 0.4 * i / trail.length
                ctx.fillStyle = theme.accent
                ctx.beginPath()
                ctx.arc(x, y, 3, 0, 2 * Math.PI)
                ctx.fill()
            }
            ctx.globalAlpha = 1
            const [x, y] = at(Qt.point(root.instruments.gLat, root.instruments.gLong))
            ctx.fillStyle = theme.accent
            ctx.beginPath()
            ctx.arc(x, y, 8, 0, 2 * Math.PI)
            ctx.fill()
        }
    }

    Column {
        anchors { left: canvas.right; leftMargin: 14; right: parent.right; verticalCenter: parent.verticalCenter }
        spacing: 4
        Text {
            text: Math.hypot(root.instruments.gLat, root.instruments.gLong).toLocaleString(Qt.locale(), 'f', 2) + " g"
            color: theme.text
            font.pixelSize: 26
            font.weight: Font.Bold
            font.features: { "tnum": 1 }
        }
        Text {
            text: qsTr("peak %1 g").arg(root.instruments.peakG.toLocaleString(Qt.locale(), 'f', 2))
            color: theme.label
            font.pixelSize: 14
        }
    }
}
