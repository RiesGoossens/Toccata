import QtQuick
import Toccata

// A button that the Tab key reaches.
Rectangle {
    id: button

    property alias text: label.text
    property string key // shown beside the text
    property bool chosen: false
    property bool primary: false // what the window is for
    signal clicked

    implicitWidth: content.implicitWidth + Theme.px(24)
    implicitHeight: Theme.px(32)
    radius: Theme.px(4)
    opacity: enabled ? 1 : 0.5
    color: primary ? (mouse.containsMouse ? Qt.darker(Theme.accent, 1.12) : Theme.accent) : chosen ? Theme.chosen : mouse.containsMouse ? Theme.hover : Theme.cap
    border.color: activeFocus ? (primary ? Theme.ink : Theme.accent) : chosen || primary ? Theme.accent : Theme.capEdge
    border.width: activeFocus ? 2 : 1
    activeFocusOnTab: true

    Accessible.role: Accessible.Button
    Accessible.name: label.text
    Accessible.description: key
    Accessible.checked: chosen
    Accessible.onPressAction: button.clicked()

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            event.accepted = true
            button.clicked()
        }
    }

    Row {
        id: content
        anchors.centerIn: parent
        spacing: Theme.px(8)
        Text {
            id: label
            anchors.verticalCenter: parent.verticalCenter
            color: button.primary ? Theme.paper : Theme.ink
            font.pixelSize: Theme.px(13)
            font.bold: button.chosen
            Accessible.ignored: true
        }
        KeyCap {
            visible: button.key !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: button.key
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onClicked: button.clicked()
    }
}
