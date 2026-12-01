import QtQuick
import "Units.js" as Units

// A horizontal bar with labels under it: fuel (E to F), load, throttle.
Item {
    id: bar
    property double value: NaN
    property double min: 0
    property double max: 100
    property var zones: []
    property var labels: []
    property string unit
    property int decimals: 0
    readonly property double fraction: isNaN(value) ? 0 : Math.min(1, Math.max(0, (value - min) / (max - min)))
    readonly property string zone: isNaN(value) ? "" : Units.zoneAt(zones, value)

    Text {
        id: figure
        anchors { left: parent.left; top: parent.top }
        text: isNaN(bar.value) ? "––" : bar.value.toLocaleString(Qt.locale(), 'f', bar.decimals) + " " + bar.unit
        color: bar.zone === "danger" ? theme.danger : theme.text
        font.pixelSize: Math.max(18, Math.round(Math.min(bar.height * 0.32, bar.width * 0.2)))
        font.weight: Font.Bold
        font.features: { "tnum": 1 }
    }

    Item {
        id: track
        anchors { left: parent.left; right: parent.right; bottom: names.top; bottomMargin: 6 }
        height: Math.max(10, bar.height * 0.14)

        Rectangle { anchors.fill: parent; radius: Math.min(4, theme.radius); color: theme.track }
        Repeater {
            model: bar.zones
            delegate: Rectangle {
                required property var modelData
                x: (modelData.from - bar.min) / (bar.max - bar.min) * track.width
                width: (modelData.to - modelData.from) / (bar.max - bar.min) * track.width
                height: 3
                anchors.bottom: parent.bottom
                color: Units.zoneColor(modelData.kind, theme)
            }
        }
        Rectangle {
            width: track.width * bar.fraction
            height: parent.height - 3
            radius: Math.min(4, theme.radius)
            color: bar.zone === "danger" ? theme.danger : theme.accent
            Behavior on width { NumberAnimation { duration: 200 } }
        }
    }

    Item {
        id: names
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 18
        Repeater {
            model: bar.labels
            delegate: Text {
                required property var modelData
                required property int index
                x: bar.labels.length > 1 ? index / (bar.labels.length - 1) * (names.width - width) : 0
                text: modelData
                color: theme.label
                font.pixelSize: 13
            }
        }
    }
}
