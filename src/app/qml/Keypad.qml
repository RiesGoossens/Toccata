import QtQuick
import Toccata

// The number pad on the screen: what each key does now, and the other key for it. Click to press.
Rectangle {
    id: pad

    required property var app
    readonly property real cell: Theme.px(56)
    readonly property real gap: Theme.px(5)

    implicitWidth: 4 * cell + 3 * gap + Theme.px(24)
    color: Theme.paper

    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Keypad, page %1 of 2").arg(app.keypadPage)

    Rectangle {
        width: 1
        height: parent.height
        color: Theme.edge
    }

    Item {
        x: Theme.px(12)
        y: Theme.px(12)
        width: 4 * pad.cell + 3 * pad.gap
        height: 5 * pad.cell + 4 * pad.gap

        Column {
            width: pad.cell
            height: pad.cell
            Text {
                text: qsTr("Page")
                color: Theme.quiet
                font.pixelSize: Theme.px(12)
            }
            Text {
                text: pad.app.keypadPage + " / 2"
                color: Theme.ink
                font.pixelSize: Theme.px(17)
                font.bold: true
            }
        }
        Repeater {
            model: pad.app.keypad
            Rectangle {
                id: key
                required property var modelData
                x: modelData.column * (pad.cell + pad.gap)
                y: modelData.row * (pad.cell + pad.gap)
                width: modelData.columns * (pad.cell + pad.gap) - pad.gap
                height: modelData.rows * (pad.cell + pad.gap) - pad.gap
                radius: Theme.px(5)
                color: modelData.on || (mouse.containsMouse && modelData.title) ? Theme.chosen : Theme.cap
                border.color: modelData.on ? Theme.accent : Theme.edge
                border.width: modelData.on ? 2 : 1

                Accessible.ignored: modelData.title === ""
                Accessible.role: Accessible.Button
                Accessible.name: modelData.title
                Accessible.checked: modelData.on
                Accessible.onPressAction: pad.app.pressKey(modelData.key)

                Text {
                    x: Theme.px(5)
                    y: Theme.px(3)
                    text: key.modelData.key.substring(3)
                    color: Theme.quiet
                    font.pixelSize: Theme.px(11)
                    Accessible.ignored: true
                }
                MusicSymbol {
                    visible: key.modelData.symbol !== 0
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: Theme.px(1)
                    width: Theme.px(40)
                    height: Theme.px(46)
                    symbol: key.modelData.symbol
                    color: Theme.ink
                }
                Text {
                    visible: key.modelData.symbol === 0
                    anchors.centerIn: parent
                    width: parent.width - Theme.px(6)
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: key.modelData.text
                    color: Theme.ink
                    font.pixelSize: Theme.px(11)
                    Accessible.ignored: true
                }
                Text {
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: Theme.px(3)
                    text: key.modelData.other
                    color: Theme.quiet
                    font.pixelSize: Theme.px(10)
                    Accessible.ignored: true
                }
                MouseArea {
                    id: mouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: if (key.modelData.title) pad.app.pressKey(key.modelData.key)
                }
            }
        }
    }
}
