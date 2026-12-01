import QtQuick

// 0 to 100 km/h, or 0 to 60 mph: armed when the car stops, runs from the first movement,
// stops at the target.
Item {
    id: root
    property var instruments: backend.instruments

    function seconds(s) {
        return qsTr("%1 s").arg(s.toLocaleString(Qt.locale(), 'f', 1))
    }

    Column {
        anchors.fill: parent
        spacing: 6

        Text {
            text: {
                const state = root.instruments.launchState
                if (state === "running" || state === "done")
                    return root.seconds(root.instruments.launchElapsed)
                return "––"
            }
            color: root.instruments.launchState === "done" ? theme.accent : theme.text
            // Fits "88.8 s" in the panel's width as well as its height.
            font.pixelSize: Math.round(Math.min(root.height * 0.32, root.width * 0.22))
            font.weight: Font.Bold
            font.features: { "tnum": 1 }
        }

        Rectangle {
            width: parent.width
            height: 6
            radius: 3
            color: theme.track
            Rectangle {
                width: parent.width * root.instruments.launchProgress
                height: parent.height
                radius: 3
                color: theme.accent
                Behavior on width { NumberAnimation { duration: 150 } }
            }
        }

        Text {
            width: parent.width
            elide: Text.ElideRight
            text: {
                switch (root.instruments.launchState) {
                case "ready": return qsTr("Ready: go when you can")
                case "running": return qsTr("Running")
                case "done": return qsTr("Done. Stop to go again")
                default: return qsTr("Stop the car to start")
                }
            }
            color: theme.label
            font.pixelSize: 14
        }

        Text {
            text: root.instruments.bestLaunch > 0
                  ? qsTr("Best %1").arg(root.seconds(root.instruments.bestLaunch)) : qsTr("No best yet")
            color: theme.text
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }
    }
}
