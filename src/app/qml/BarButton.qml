import QtQuick
import QtQuick.Controls.Basic
import Toccata

// A toolbar button, with its key below it. It never takes the keyboard from the score; everything here
// is in the menus too.
Rectangle {
    id: button

    required property var app
    property var entry: ({}) // as Controller describes it: action, title, keys, reason, on
    property string icon
    property int iconSize: 20
    property int symbol: 0
    property string text
    property bool opens: false // something with more choices
    property bool showKeys: false // beside the text instead of below it
    property bool framed: false
    property bool captioned: Theme.buttonKeys && !showKeys
    property bool on: !!entry.on
    readonly property bool usable: !entry.reason
    signal clicked

    onClicked: if (entry.action !== undefined) app.runAction(entry.action)

    implicitWidth: Math.max(Theme.px(36), content.implicitWidth + Theme.px(text || opens ? 16 : 10), captioned ? caption.implicitWidth + Theme.px(8) : 0)
    implicitHeight: Theme.px(captioned ? 44 : 32)
    radius: Theme.px(8)
    color: on ? (app.writing ? Theme.chosenWrite : Theme.chosen) : mouse.containsMouse && usable ? Theme.hover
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
        anchors.horizontalCenter: parent.horizontalCenter
        y: button.captioned ? Theme.px(2) : (button.height - height) / 2
        height: Theme.px(28)
        spacing: Theme.px(button.opens ? 3 : 7)
        opacity: button.usable ? 1 : Theme.highContrast ? 0.6 : 0.35
        ToolIcon {
            visible: button.icon !== ""
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.px(button.iconSize)
            height: width
            name: button.icon
            color: Theme.ink
        }
        MusicSymbol {
            visible: button.symbol !== 0
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.px(button.text ? 14 : 24)
            height: Theme.px(32)
            scale: button.symbol === 0xE1E7 ? 1.7 : 1 // the dot
            symbol: button.symbol
            color: Theme.ink
        }
        Text {
            visible: text !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: button.text
            color: Theme.ink
            font.pixelSize: Theme.px(13)
            Accessible.ignored: true
        }
        ToolIcon {
            visible: button.opens
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.px(12)
            height: width
            name: "down"
            color: Theme.quiet
        }
        KeyCap {
            visible: button.showKeys && text !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: button.entry.keys || ""
        }
    }
    Text {
        id: caption
        visible: button.captioned
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.px(29)
        text: button.entry.keys || ""
        color: Theme.quiet
        font.pixelSize: Theme.px(10)
        Accessible.ignored: true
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
