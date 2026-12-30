import QtQuick
import Toccata

// A key's name, drawn like a key. Clicking it can stand in for pressing it.
Rectangle {
    id: cap

    property alias text: label.text
    property bool clickable: false
    property bool current: false
    signal clicked

    implicitWidth: Math.max(label.implicitWidth + Theme.px(12), implicitHeight)
    implicitHeight: label.implicitHeight + Theme.px(5)
    radius: Theme.px(4)
    color: current ? Theme.accent : Theme.capEdge

    Accessible.ignored: !clickable
    Accessible.role: Accessible.Button
    Accessible.name: label.text
    Accessible.onPressAction: cap.clicked()

    // The top of the key, a little higher than its front.
    Rectangle {
        anchors.fill: parent
        anchors.margins: cap.current ? 2 : 1
        anchors.bottomMargin: cap.current ? 2 : Theme.px(2)
        radius: cap.radius - 1
        color: cap.current || (mouse.containsMouse && cap.clickable) ? Theme.chosen : Theme.cap
    }
    Text {
        id: label
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -0.5
        color: Theme.ink
        font.pixelSize: Theme.px(12)
        font.weight: Font.DemiBold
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
