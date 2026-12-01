import QtQuick

// The trip since the session started: distance, time, average and top speed.
Item {
    id: trip
    property var instruments: backend.instruments
    readonly property bool imperial: instruments.units === "mph"
    property double now: Date.now() / 1000

    Timer { interval: 1000; running: true; repeat: true; onTriggered: trip.now = Date.now() / 1000 }

    readonly property double seconds: instruments.tripStart > 0 ? Math.max(0, now - instruments.tripStart) : 0
    readonly property double distance: instruments.tripMetres / 1000 / (imperial ? 1.609344 : 1)

    Column {
        anchors.fill: parent
        spacing: 4
        Text {
            text: trip.distance.toLocaleString(Qt.locale(), 'f', 1) + (trip.imperial ? " mi" : " km")
            color: theme.text
            font.pixelSize: Math.max(18, Math.round(Math.min(trip.height * 0.3, trip.width * 0.18)))
            font.weight: Font.Bold
            font.features: { "tnum": 1 }
        }
        Text {
            text: {
                const h = Math.floor(trip.seconds / 3600), m = Math.floor(trip.seconds / 60) % 60
                return qsTr("%1 h %2 min").arg(h).arg(m)
            }
            color: theme.text
            font.pixelSize: 15
        }
        Text {
            readonly property double avg: trip.seconds > 0 ? trip.distance / (trip.seconds / 3600) : 0
            readonly property double topSpeed: trip.instruments.maxKmh / (trip.imperial ? 1.609344 : 1)
            text: qsTr("avg %1 · top %2 %3").arg(Math.round(avg)).arg(Math.round(topSpeed)).arg(trip.imperial ? "mph" : "km/h")
            color: theme.label
            font.pixelSize: 14
        }
    }
}
