import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import Toccata

// The top of the main window. On Windows it is the title bar, with the menu bar in it; elsewhere the
// system draws a title bar above it and this is only the menu bar.
Rectangle {
    id: bar

    required property var app
    required property var frame
    property bool showMenu: true
    property bool menuEnabled: true
    property string title
    property bool active: true
    signal menuClosed

    readonly property bool custom: frame.custom
    readonly property real lineHeight: Math.max(32, Theme.px(30))
    readonly property real buttonWidth: 46 // like those of other programs, at any size of the interface
    readonly property real sides: logo.width + 3 * buttonWidth + 40 // and some room to drag the window
    // The menu bar goes below when it does not fit beside the buttons.
    readonly property bool stacked: custom && showMenu && menuBar.implicitWidth + sides > width

    implicitHeight: (custom ? frame.inset + lineHeight : 0) + (showMenu && (stacked || !custom) ? menuBar.implicitHeight + 2 : 0)
    color: Theme.window

    function openFirst() { menuBar.itemAt(0).click() }
    function isOpen() {
        for (let i = 0; i < menuBar.count; ++i) {
            if (menuBar.menuAt(i).opened)
                return true
        }
        return false
    }

    Component.onCompleted: {
        frame.setItems(bar, menuBar, minimize, maximize, close)
        for (const menu of app.menus)
            menuBar.addMenu(menuMaker.createObject(menuBar, { items: menu.items, title: menu.title }))
    }

    Item {
        id: logo
        visible: bar.custom
        y: bar.frame.inset
        width: bar.custom ? 40 : 0
        height: bar.lineHeight
        Image {
            anchors.centerIn: parent
            width: 16
            height: 16
            source: "qrc:/resources/logo/toccata.png"
            sourceSize: Qt.size(32, 32)
            Accessible.ignored: true
        }
    }

    MenuBar {
        id: menuBar
        x: bar.custom && !bar.stacked ? logo.width : 0
        y: !bar.custom ? 1 : bar.stacked ? bar.frame.inset + bar.lineHeight : bar.frame.inset + (bar.lineHeight - height) / 2
        visible: bar.showMenu
        enabled: bar.menuEnabled
        spacing: 0
        padding: Theme.px(2)
        background: null
        delegate: MenuBarItem {
            id: heading
            padding: 0
            leftPadding: Theme.px(bar.width < Theme.px(420) ? 5 : 10)
            rightPadding: leftPadding
            implicitHeight: Theme.px(26)
            font.pixelSize: Theme.px(13)
            palette.windowText: Theme.ink
            palette.buttonText: Theme.ink
            focusPolicy: Qt.NoFocus
            background: Rectangle {
                radius: Theme.px(4)
                color: heading.highlighted || heading.down ? Theme.chosen : heading.hovered ? Theme.hover : "transparent"
            }
        }
        Component {
            id: menuMaker
            AppMenu { app: bar.app; onClosed: Qt.callLater(bar.menuClosed) }
        }
    }

    Text {
        readonly property real from: bar.showMenu && !bar.stacked ? menuBar.x + menuBar.width + 12 : logo.width
        // In the middle of the window if there is room, or else in the middle of what is free.
        readonly property real free: bar.width - from - 3 * bar.buttonWidth - 12
        visible: bar.custom && free > 60
        x: Math.max(from, Math.min((bar.width - width) / 2, from + free - width))
        y: bar.frame.inset
        width: Math.min(implicitWidth, free)
        height: bar.lineHeight
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        text: bar.title
        color: bar.active ? Theme.ink : Theme.quiet
        font.pixelSize: Theme.px(12)
        Accessible.ignored: true // the window has this name
    }

    component CaptionButton: Rectangle {
        id: button
        required property int part
        required property string icon
        required property string name
        readonly property bool under: bar.frame.hovered === part || mouse.containsMouse
        readonly property bool strong: part === WindowFrame.Close && under
        visible: bar.custom
        width: bar.buttonWidth
        height: bar.frame.inset + bar.lineHeight // up to the edge of the screen when maximized
        color: strong ? "#c42b1c" : under ? Theme.hover : "transparent"
        opacity: bar.frame.pressed === part ? 0.8 : 1
        Accessible.role: Accessible.Button
        Accessible.name: name
        Accessible.onPressAction: bar.frame.press(part)
        ToolIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            y: bar.frame.inset + (bar.lineHeight - height) / 2
            width: 16
            height: 16
            name: button.icon
            color: button.strong ? "#ffffff" : bar.active ? Theme.ink : Theme.quiet
        }
        MouseArea { // on Windows the system tells about the mouse here
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            onClicked: bar.frame.press(button.part)
        }
    }
    CaptionButton {
        id: minimize
        objectName: "minimize"
        anchors.right: maximize.left
        part: WindowFrame.Minimize
        icon: "minimize"
        name: qsTr("Minimize")
    }
    CaptionButton {
        id: maximize
        objectName: "maximize"
        readonly property bool isMaximized: Window.window?.visibility === Window.Maximized
        anchors.right: close.left
        part: WindowFrame.Maximize
        icon: isMaximized ? "restore" : "maximize"
        name: isMaximized ? qsTr("Restore") : qsTr("Maximize")
    }
    CaptionButton {
        id: close
        objectName: "closeWindow"
        anchors.right: parent.right
        part: WindowFrame.Close
        icon: "close"
        name: qsTr("Close")
    }
}
