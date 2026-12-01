import QtQuick

// A titled panel. Children go in the area under the title.
Rectangle {
    id: panel
    property string title
    // A gauge in its danger zone: a red frame, the same red as the zone.
    property bool alert: false
    default property alias content: body.data

    color: theme.surface
    radius: theme.radius
    border.width: alert ? 3 : 0
    border.color: theme.danger

    Text {
        id: heading
        anchors { left: parent.left; top: parent.top; leftMargin: 14; topMargin: 10 }
        text: panel.title
        color: theme.label
        font.pixelSize: 13
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 1
    }

    Item {
        id: body
        anchors { left: parent.left; right: parent.right; top: heading.bottom; bottom: parent.bottom; margins: 12 }
    }
}
