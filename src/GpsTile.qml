import QtQuick

// The car's own GPS: fix or not, and how many satellites it hears.
Item {
    id: gps
    Column {
        anchors.fill: parent
        spacing: 6
        Text {
            text: backend.fix ? qsTr("Fix") : qsTr("Searching")
            color: backend.fix ? theme.text : theme.label
            font.pixelSize: Math.max(18, Math.round(gps.height * 0.26))
            font.weight: Font.Bold
        }
        Row {
            spacing: 4
            Repeater {
                model: 12
                delegate: Rectangle {
                    required property int index
                    width: 8
                    height: 10 + index * 2
                    anchors.bottom: parent.bottom
                    radius: 1
                    color: index < backend.satellites ? theme.accent : theme.track
                }
            }
        }
        Text {
            text: qsTr("%n satellites", "", backend.satellites)
            color: theme.label
            font.pixelSize: 14
        }
    }
}
