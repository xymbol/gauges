import QtQuick

// Altitude over the last ten minutes of samples, with the current height and the last
// minute's climb.
Item {
    id: root
    property var instruments: backend.instruments
    // Feet with mph, metres with km/h.
    readonly property bool feet: instruments.units === "mph"
    function inUnits(m) { return Math.round(feet ? m / 0.3048 : m) }
    onFeetChanged: canvas.requestPaint()

    Connections {
        target: root.instruments
        function onAltitudeChanged() { canvas.requestPaint() }
    }

    Column {
        id: figures
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: 130
        spacing: 4
        Text {
            text: {
                if (!root.instruments.altitudes.length)
                    return "––"
                const v = root.inUnits(root.instruments.altitude).toLocaleString(Qt.locale(), 'f', 0)
                return root.feet ? qsTr("%1 ft").arg(v) : qsTr("%1 m").arg(v)
            }
            color: theme.text
            font.pixelSize: 26
            font.weight: Font.Bold
        }
        Text {
            visible: root.instruments.altitudes.length > 1
            text: {
                const c = root.inUnits(root.instruments.climb)
                const v = (c > 0 ? "+" : "") + c.toLocaleString(Qt.locale(), 'f', 0)
                return root.feet ? qsTr("%1 ft in a minute").arg(v) : qsTr("%1 m in a minute").arg(v)
            }
            color: theme.label
            font.pixelSize: 14
        }
    }

    // Canvases paint once with the colours of that moment: repaint on a theme change.
    Connections {
        target: theme
        function onChanged() { canvas.requestPaint() }
    }

    Canvas {
        id: canvas
        anchors { left: parent.left; right: figures.left; rightMargin: 14; top: parent.top; bottom: parent.bottom }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const values = root.instruments.altitudes
            if (values.length < 2)
                return
            let lo = Math.min(...values), hi = Math.max(...values)
            // At least 20 m of range, so GPS noise on flat roads stays flat.
            if (hi - lo < 20) { const mid = (hi + lo) / 2; lo = mid - 10; hi = mid + 10 }
            const x = i => i / (values.length - 1) * width
            const y = v => height - 2 - (v - lo) / (hi - lo) * (height - 4)
            ctx.beginPath()
            ctx.moveTo(0, height)
            for (let i = 0; i < values.length; i++)
                ctx.lineTo(x(i), y(values[i]))
            ctx.lineTo(width, height)
            ctx.closePath()
            ctx.globalAlpha = 0.18
            ctx.fillStyle = theme.accent
            ctx.fill()
            ctx.globalAlpha = 1
            ctx.beginPath()
            for (let i = 0; i < values.length; i++)
                i ? ctx.lineTo(x(i), y(values[i])) : ctx.moveTo(x(i), y(values[i]))
            ctx.strokeStyle = theme.accent
            ctx.lineWidth = 2
            ctx.stroke()
        }
    }
}
