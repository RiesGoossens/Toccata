import QtQuick
import Toccata

// A key's name, drawn like a key. Clicking it can stand in for pressing it.
Rectangle {
    id: cap

    property alias text: label.text
    property bool clickable: false
    property bool current: false
    signal clicked

    implicitWidth: Math.max(label.implicitWidth + Theme.px(10), implicitHeight)
    implicitHeight: label.implicitHeight + Theme.px(4)
    radius: Theme.px(3)
    color: current || (mouse.containsMouse && clickable) ? Theme.chosen : Theme.cap
    border.color: current ? Theme.accent : Theme.edge
    border.width: current ? 2 : 1

    Accessible.ignored: !clickable
    Accessible.role: Accessible.Button
    Accessible.name: label.text
    Accessible.onPressAction: cap.clicked()

    Text {
        id: label
        anchors.centerIn: parent
        color: Theme.ink
        font.pixelSize: Theme.px(12)
        Accessible.ignored: true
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
