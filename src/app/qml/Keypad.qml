import QtQuick
import QtQuick.Window
import Toccata

// The number pad on the screen: what each key does now, and the other key for it. Click to press.
// A window of its own that never takes the keyboard from the score.
Window {
    id: pad

    required property var app
    required property Window main
    property bool wanted: false
    readonly property real cell: Theme.px(56)
    readonly property real gap: Theme.px(5)

    // Puts it where it was left, or else at the lower right of the score.
    function place() {
        placing = true
        const spot = app.keypadPlace(Qt.size(width, height), Qt.rect(main.x, main.y, main.width, main.height))
        x = spot.x
        y = spot.y
        placing = false
    }
    // Remembers where the user leaves it.
    property bool placing: false
    function moved() {
        if (visible && !placing)
            settle.restart()
    }
    onXChanged: moved()
    onYChanged: moved()
    Timer {
        id: settle
        interval: 300
        onTriggered: if (pad.visible) pad.app.keypadMoved(Qt.point(pad.x, pad.y))
    }
    onClosing: close => {
        close.accepted = false
        app.runCommand("app.keypad")
    }

    // The four corners of the main window in turn, so that no mouse is needed.
    property int corner: 0
    function nextCorner() {
        corner = (corner + 1) % 4
        const right = main.width - width - 24
        const low = main.height - height - Theme.px(90)
        placing = true
        x = main.x + (corner < 2 ? right : 24)
        y = main.y + Math.max(0, corner === 0 || corner === 3 ? low : Theme.px(120))
        app.keypadMoved(Qt.point(x, y))
        place()
    }

    onWantedChanged: {
        if (wanted)
            place()
        visible = wanted
    }
    Component.onCompleted: if (wanted) { place(); visible = true }
    onWidthChanged: if (visible) place()

    // The flags below keep the keyboard in the score. Should a system ignore them, give it back.
    onActiveChanged: if (active) main.requestActivate()

    transientParent: main
    flags: Qt.Tool | Qt.CustomizeWindowHint | Qt.WindowTitleHint | Qt.WindowCloseButtonHint | Qt.WindowDoesNotAcceptFocus
    title: qsTr("Keypad")
    color: Theme.window
    readonly property real fixedWidth: 4 * cell + 3 * gap + Theme.px(24)
    readonly property real fixedHeight: 5 * cell + 4 * gap + Theme.px(24) + footer.height
    width: fixedWidth
    height: fixedHeight
    minimumWidth: fixedWidth
    maximumWidth: fixedWidth
    minimumHeight: fixedHeight
    maximumHeight: fixedHeight

    Rectangle {
        anchors.fill: parent
        color: Theme.window

        Accessible.role: Accessible.Grouping
        Accessible.name: qsTr("Keypad, page %1 of 2").arg(pad.app.keypadPage)
    }
    Rectangle {
        id: footer
        anchors.bottom: parent.bottom
        width: parent.width
        height: Theme.px(28)
        visible: pad.app.keypadKey !== ""
        color: Theme.window
        Row {
            x: Theme.px(12)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.px(5)
            KeyCap { text: pad.app.keypadKey }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Close")
                color: Theme.quiet
                font.pixelSize: Theme.px(12)
            }
        }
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
                radius: Theme.px(8)
                color: modelData.on && pad.app.writing ? Theme.chosenWrite : modelData.on || (mouse.containsMouse && modelData.title) ? Theme.chosen : Theme.cap
                border.color: modelData.on ? (pad.app.writing ? Theme.writeLine : Theme.accent) : Theme.capEdge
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
