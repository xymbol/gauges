import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    // A 1060x480 car screen; any car screen works, the layout follows the window.
    width: 1060
    height: 480
    minimumWidth: 480
    minimumHeight: 320
    visible: true
    title: "Gauges"
    color: theme.background
    visibility: startFullScreen ? Window.FullScreen : Window.AutomaticVisibility

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    readonly property var dashboard: backend.dashboard
    readonly property var shown: dashboard.gauges
    // The first dial in the order takes the large slot; an alert on a meter goes to the front
    // of the tiles without knocking the dial out.
    readonly property string hero: shown.find(g => dashboard.canBeHero(g)) || ""
    readonly property var rest: shown.filter(g => g !== hero)
    readonly property int gap: 10

    // The grid that gives `n` tiles (or as many as fit, most relevant first) the largest size,
    // with no tile under 200x140 and few empty cells.
    function arrange(n, w, h) {
        for (let count = n; count >= 1; count--) {
            let best = null
            for (let cols = 1; cols <= count; cols++) {
                const rows = Math.ceil(count / cols)
                const tw = (w - (cols - 1) * gap) / cols, th = (h - (rows - 1) * gap) / rows
                if (tw < 200 || th < 140)
                    continue
                const empty = cols * rows - count
                const size = Math.min(tw / 1.3, th)
                const score = size - empty * 40
                if (!best || score > best.score)
                    best = { cols: cols, rows: rows, count: count, score: score }
            }
            if (best)
                return best
        }
        return { cols: 1, rows: 1, count: n ? 1 : 0 }
    }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    // Esc only closes the keys overlay; it never quits.
    Shortcut { sequence: "Esc"; context: Qt.ApplicationShortcut; enabled: win.helpVisible; onActivated: win.helpVisible = false }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; onActivated: backend.instruments.resetPeak() }
    Shortcut { sequence: "U"; context: Qt.ApplicationShortcut; onActivated: backend.instruments.toggleUnits() }
    Shortcut { sequence: "T"; context: Qt.ApplicationShortcut; onActivated: backend.instruments.resetTrip() }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; onActivated: win.dashboard.toggleSpeedCurve() }
    Shortcut { sequence: "F"; context: Qt.ApplicationShortcut
               onActivated: win.visibility = win.visibility === Window.FullScreen ? Window.AutomaticVisibility : Window.FullScreen }
    Shortcut { sequence: "Shift+B"; context: Qt.ApplicationShortcut; onActivated: forgetBest.open() }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; onActivated: win.dashboard.setSet("auto") }
    Repeater {
        model: win.dashboard.sets.slice(1)
        delegate: Item {
            required property string modelData
            required property int index
            Shortcut { sequence: String(index + 1); context: Qt.ApplicationShortcut; onActivated: win.dashboard.setSet(modelData) }
        }
    }

    Item {
        id: board
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: setBar.top; margins: win.gap }
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        readonly property bool wide: width / Math.max(1, height) > 1.25
        // With tiles beside it, the hero is square; alone, it takes the whole area.
        readonly property real heroWidth: !win.hero ? 0 : !win.rest.length ? width : wide ? Math.min(height, width * 0.5) : width
        readonly property real heroHeight: !win.hero ? 0 : !win.rest.length ? height : wide ? height : Math.min(width * 0.75, height * 0.55)
        readonly property real gridX: wide && win.hero && win.rest.length ? heroWidth + win.gap : 0
        readonly property real gridY: !wide && win.hero && win.rest.length ? heroHeight + win.gap : 0
        readonly property real gridWidth: width - gridX
        readonly property real gridHeight: height - gridY
        readonly property var layout: win.arrange(win.rest.length, gridWidth, gridHeight)

        GaugeView {
            visible: win.hero !== ""
            gaugeId: win.hero
            width: board.heroWidth
            height: board.heroHeight
        }

        Grid {
            x: board.gridX
            y: board.gridY
            columns: board.layout.cols
            spacing: win.gap
            Repeater {
                model: win.rest.slice(0, board.layout.count)
                delegate: Panel {
                    required property string modelData
                    alert: win.dashboard.alerts.indexOf(modelData) >= 0
                    width: (board.gridWidth - (board.layout.cols - 1) * win.gap) / board.layout.cols
                    height: (board.gridHeight - (board.layout.rows - 1) * win.gap) / board.layout.rows
                    title: {
                        if (modelData === "launch")
                            return backend.instruments.units === "mph" ? qsTr("0 to 60 mph") : qsTr("0 to 100 km/h")
                        return qsTr(win.dashboard.spec(modelData).title)
                    }
                    GaugeView { anchors.fill: parent; gaugeId: modelData }
                    TapHandler {
                        onTapped: {
                            if (modelData === "gmeter") backend.instruments.resetPeak()
                        }
                    }
                }
            }
        }

        // A set with nothing to show says what it is waiting for.
        Column {
            anchors.centerIn: parent
            visible: win.shown.length === 0 && (backend.mode !== "socket" || backend.session || backend.obdConnected)
            spacing: 8
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("No data for %1 yet").arg(win.dashboard.setTitle(win.dashboard.set))
                color: theme.text
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: win.dashboard.set === "engine" && !backend.obdConnected
                      ? qsTr("Engine gauges need an OBD adapter publishing engine data")
                      : qsTr("Waiting for the car to send it")
                color: theme.label
                font.pixelSize: 15
            }
        }
    }

    // The sets, to tap in the car or pick with A and 1 to 4.
    Row {
        id: setBar
        anchors { left: parent.left; bottom: parent.bottom; leftMargin: win.gap; bottomMargin: 6 }
        height: 30
        spacing: 6
        Repeater {
            model: win.dashboard.sets
            delegate: Rectangle {
                required property string modelData
                readonly property bool current: win.dashboard.set === modelData
                width: label.implicitWidth + 24
                height: 30
                radius: Math.min(15, theme.radius)
                color: current ? theme.accent : theme.surface
                Text {
                    id: label
                    anchors.centerIn: parent
                    text: qsTr(win.dashboard.setTitle(parent.modelData))
                    color: parent.current ? theme.accentForeground : theme.label
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                TapHandler { onTapped: win.dashboard.setSet(parent.modelData) }
            }
        }
    }

    Text {
        anchors { right: parent.right; verticalCenter: setBar.verticalCenter; rightMargin: 14 }
        text: {
            const hidden = win.rest.length - board.layout.count
            const parts = []
            if (hidden > 0)
                parts.push(qsTr("+%n more", "", hidden))
            parts.push(backend.mode === "demo" ? qsTr("demo") : backend.mode === "replay" ? qsTr("replay") : backend.carName)
            return parts.filter(p => p).join("  ·  ")
        }
        color: backend.mode === "socket" ? theme.label : theme.accent
        font.pixelSize: 12
    }

    // Nothing to show until carscreen or the OBD reader is there; say why instead of drawing
    // zeros. Engine gauges work without a car session.
    Rectangle {
        anchors.fill: parent
        visible: backend.mode === "socket" && !backend.session && !backend.obdConnected
        color: theme.background
        opacity: 0.96
        Column {
            anchors.centerIn: parent
            spacing: 8
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: backend.connected ? qsTr("Waiting for a car session") : qsTr("Waiting for carscreen")
                color: theme.text
                font.pixelSize: 26
                font.weight: Font.DemiBold
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Start a session with CARSCREEN_EVENTS=1, run carobd, or run gauges --demo")
                color: theme.label
                font.pixelSize: 15
            }
        }
    }

    Dialog {
        id: forgetBest
        anchors.centerIn: parent
        modal: true
        title: backend.instruments.units === "mph" ? qsTr("Forget the best 0 to 60 time?")
                                                    : qsTr("Forget the best 0 to 100 time?")
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: backend.instruments.resetBest()
    }

    Rectangle {
        anchors.fill: parent
        visible: win.helpVisible
        color: theme.background
        opacity: 0.97
        TapHandler { onTapped: win.helpVisible = false }
        Column {
            anchors.centerIn: parent
            spacing: 8
            Repeater {
                model: [
                    ["A, 1 to 4", qsTr("Auto, Drive, Performance, Engine, Trip")],
                    ["U", qsTr("Switch between km/h and mph")],
                    ["S", qsTr("Linear or progressive speedometer")],
                    ["Space", qsTr("Clear the G-meter peak and trail")],
                    ["T", qsTr("Start the trip over")],
                    ["F", qsTr("Full screen")],
                    ["Shift+B", qsTr("Forget the best time")],
                    ["?, Esc", qsTr("Show or hide this help")],
                    ["Q", qsTr("Quit")]
                ]
                delegate: Row {
                    required property var modelData
                    spacing: 24
                    Text { width: 90; text: modelData[0]; color: theme.accent; font.pixelSize: 16; font.weight: Font.DemiBold }
                    Text { text: modelData[1]; color: theme.text; font.pixelSize: 16 }
                }
            }
        }
    }
}
