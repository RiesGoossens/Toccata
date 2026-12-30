import QtQuick
import Toccata

// The strip with buttons at the bottom of a pop-up window. The first button is what Enter does.
Rectangle {
    id: strip

    property var buttons: [] // {label, key}
    signal chosen(int index)

    implicitWidth: row.implicitWidth + Theme.px(40)
    implicitHeight: flow.height + Theme.px(32)
    color: Theme.window

    Rectangle { width: parent.width; height: 1; color: Theme.cardEdge }
    Row { // only to know how wide the buttons are on one line
        id: row
        visible: false
        spacing: flow.spacing
        Repeater { model: strip.buttons; TextButton { required property var modelData; text: modelData.label; key: modelData.key } }
    }
    Flow {
        id: flow
        x: Theme.px(20)
        y: Theme.px(16)
        width: parent.width - 2 * x
        layoutDirection: Qt.RightToLeft
        spacing: Theme.px(8)
        Repeater {
            model: strip.buttons.length
            TextButton {
                required property int index
                readonly property int place: strip.buttons.length - 1 - index // laid out from the right
                text: strip.buttons[place]?.label ?? ""
                key: strip.buttons[place]?.key ?? ""
                primary: place === 0
                activeFocusOnTab: false // each has a key
                onClicked: strip.chosen(place)
            }
        }
    }
}
