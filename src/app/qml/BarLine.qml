import QtQuick
import Toccata

// Between groups of buttons in a toolbar.
Item {
    implicitWidth: Theme.px(17)
    implicitHeight: Theme.px(Theme.buttonKeys ? 44 : 32)
    Rectangle {
        anchors.centerIn: parent
        width: 1
        height: Theme.px(22)
        color: Theme.edge
    }
}
