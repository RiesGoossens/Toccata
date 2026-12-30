import QtQuick
import Toccata

// A button that the Tab key reaches.
Rectangle {
    id: button

    property alias text: label.text
    property bool chosen: false
    signal clicked

    implicitWidth: label.implicitWidth + Theme.px(20)
    implicitHeight: Theme.px(30)
    radius: Theme.px(6)
    opacity: enabled ? 1 : 0.5
    color: chosen || mouse.containsMouse ? Theme.chosen : Theme.cap
    border.color: activeFocus || chosen ? Theme.accent : Theme.capEdge
    border.width: activeFocus ? 2 : 1
    activeFocusOnTab: true

    Accessible.role: Accessible.Button
    Accessible.name: label.text
    Accessible.checked: chosen
    Accessible.onPressAction: button.clicked()

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            event.accepted = true
            button.clicked()
        }
    }

    Text {
        id: label
        anchors.centerIn: parent
        color: Theme.ink
        font.pixelSize: Theme.px(13)
        font.bold: button.chosen
        Accessible.ignored: true
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onClicked: button.clicked()
    }
}
