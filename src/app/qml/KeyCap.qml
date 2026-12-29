import QtQuick
import "Style.js" as Style

// A key's name, drawn like a key. Clicking it can stand in for pressing it.
Rectangle {
    id: cap

    property alias text: label.text
    property bool clickable: false
    signal clicked

    width: label.implicitWidth + 10
    height: label.implicitHeight + 4
    radius: 3
    color: mouse.containsMouse && clickable ? Style.chosen : "#f0f2f4"
    border.color: Style.edge

    Text {
        id: label
        anchors.centerIn: parent
        color: Style.ink
        font.pixelSize: 12
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        anchors.margins: -2
        hoverEnabled: cap.clickable
        enabled: cap.clickable
        onClicked: cap.clicked()
    }
}
