import QtQuick
import QtQuick.Controls.Basic
import Toccata

// A toolbar button. It never takes the keyboard from the score; everything here is in the menus too.
Rectangle {
    id: button

    required property var app
    property var entry: ({}) // as Controller describes it: action, title, keys, reason, on
    property string icon
    property int symbol: 0
    property string text
    property bool showKeys: false
    property bool framed: false
    property bool on: !!entry.on
    readonly property bool usable: !entry.reason
    // In write mode, what is on has that mode's colour.
    readonly property bool strong: framed && on && app.writing
    readonly property color front: strong ? Theme.onBadge : Theme.ink
    signal clicked

    onClicked: if (entry.action !== undefined) app.runAction(entry.action)

    implicitWidth: Math.max(Theme.px(34), content.implicitWidth + Theme.px(text ? 18 : 6))
    implicitHeight: Theme.px(30)
    radius: Theme.px(5)
    color: strong ? Theme.write : on ? (app.writing ? Theme.chosenWrite : Theme.chosen) : mouse.containsMouse && usable ? Theme.chosen
        : framed ? Theme.cap : "transparent"
    border.width: on || framed ? 1 : 0
    border.color: on ? (app.writing ? Theme.writeLine : Theme.accent) : Theme.capEdge

    Accessible.role: Accessible.Button
    Accessible.name: entry.title || text
    Accessible.description: entry.reason || entry.keys || ""
    Accessible.checkable: entry.on !== undefined
    Accessible.checked: on
    Accessible.onPressAction: if (usable) button.clicked()

    Row {
        id: content
        anchors.centerIn: parent
        spacing: Theme.px(7)
        opacity: button.usable ? 1 : Theme.highContrast ? 0.6 : 0.4
        ToolIcon {
            visible: button.icon !== ""
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.px(22)
            height: width
            name: button.icon
            color: button.front
        }
        MusicSymbol {
            visible: button.symbol !== 0
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.px(24)
            height: Theme.px(28)
            scale: button.symbol === 0xE1E7 ? 1.7 : 1 // the dot
            symbol: button.symbol
            color: button.front
        }
        Text {
            visible: text !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: button.text
            color: button.front
            font.pixelSize: Theme.px(13)
            font.bold: button.strong
            Accessible.ignored: true
        }
        KeyCap {
            visible: button.showKeys && text !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: button.entry.keys || ""
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onClicked: if (button.usable) button.clicked()
    }
    ToolTip {
        visible: mouse.containsMouse && text !== ""
        delay: 600
        y: button.height + 4
        font.pixelSize: Theme.px(12)
        text: (button.entry.title || "") + (button.entry.reason ? " – " + button.entry.reason : button.entry.keys ? "  (" + button.entry.keys + ")" : "")
    }
}
