import QtQuick
import Toccata

// A key's name, drawn like a key. Clicking it can stand in for pressing it.
Rectangle {
    id: cap

    property string text
    property bool clickable: false
    property bool current: false
    signal clicked

    // Even numbers, so that the middle is on a whole pixel.
    implicitHeight: 2 * Math.round(Theme.px(20) / 2)
    implicitWidth: Math.max(implicitHeight, 2 * Math.ceil((label.implicitWidth + Theme.px(11)) / 2))
    radius: Theme.px(6)
    color: current || (mouse.containsMouse && clickable) ? Theme.chosen : Theme.cap
    border.color: current ? Theme.accent : Theme.capEdge
    border.width: current ? 2 : 1

    Accessible.ignored: !clickable
    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.onPressAction: cap.clicked()

    FontMetrics { id: metrics; font: label.font }
    Text {
        id: label
        // A line of text has more room above its letters than below them. Centres the letters
        // themselves: a capital, or the sign alone if that is all there is. A dot stays low.
        readonly property rect ink: {
            metrics.font // follows the size
            return metrics.tightBoundingRect(/^[^A-Za-z0-9.,]$/.test(cap.text) ? cap.text : "H")
        }
        readonly property rect wide: {
            metrics.font
            return metrics.tightBoundingRect(cap.text)
        }
        x: Math.round((cap.width - wide.width) / 2 - wide.x)
        y: Math.round(cap.height / 2 - ink.height / 2 - ink.y - baselineOffset)
        text: cap.text
        color: Theme.ink
        font.pixelSize: Theme.px(11)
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
