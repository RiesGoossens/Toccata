import QtQuick
import Toccata

// A toolbar: buttons that go to a next line when there is no room, and something at the right.
Rectangle {
    id: bar

    default property alias buttons: flow.data
    property alias atRight: right.data
    property alias lineColor: line.color
    property alias lineWidth: line.height

    implicitHeight: flow.implicitHeight + Theme.px(10)
    color: Theme.toolbar

    Flow {
        id: flow
        x: Theme.px(10)
        y: Theme.px(5)
        width: bar.width - 2 * x - (right.width > 0 ? right.width + Theme.px(8) : 0)
        spacing: Theme.px(1)
    }
    Item {
        id: right
        anchors { right: parent.right; rightMargin: Theme.px(10) }
        y: flow.y + (Theme.px(Theme.buttonKeys ? 44 : 32) - height) / 2
        width: childrenRect.width
        height: childrenRect.height
    }
    BarEdge { id: line; anchors.bottom: parent.bottom }
}
