import QtQuick
import QtQuick.Window
import Toccata

// A pop-up window with the system's own title bar. While it is open, the main window waits.
Window {
    id: dialog

    required property var app
    required property Window owner // the window that it belongs to
    required property bool wanted
    property real roomWidth: 0  // the size it asks for
    property real roomHeight: 0
    property bool resizable: false
    // The user closed it with the button in its title bar, or with Alt+F4.
    signal dismissed
    signal begun

    // Main.qml calls this as soon as this window is in front.
    function open() {
        if (visible)
            return
        const screen = owner.screen
        fit()
        const left = owner.x + (owner.width - width) / 2
        const top = owner.y + Math.min(owner.height * 0.2, Math.max(0, (owner.height - height) / 2))
        x = Math.round(Math.max(screen.virtualX, Math.min(screen.virtualX + screen.width - width, left)))
        y = Math.round(Math.max(screen.virtualY + 32, Math.min(screen.virtualY + screen.height * 0.92 - height, top)))
        visible = true
    }

    onWantedChanged: if (!wanted) visible = false
    // What it shows can change while it is open.
    onRoomHeightChanged: if (visible && !resizable) fit()
    onRoomWidthChanged: if (visible && !resizable) fit()

    function fit() {
        const w = Math.round(Math.min(roomWidth, owner.screen.width * 0.95))
        const h = Math.round(Math.min(roomHeight, owner.screen.height * 0.85))
        if (!resizable) { // first the limits, because the old ones may not allow the new size
            maximumWidth = 16777215
            maximumHeight = 16777215
            minimumWidth = w
            minimumHeight = h
        }
        width = w
        height = h
        if (!resizable) {
            maximumWidth = w
            maximumHeight = h
        }
    }

    visible: false
    transientParent: owner
    flags: Qt.Dialog | Qt.CustomizeWindowHint | Qt.WindowTitleHint | Qt.WindowSystemMenuHint | Qt.WindowCloseButtonHint
           | (resizable ? Qt.WindowMaximizeButtonHint : 0)
    minimumWidth: 360
    minimumHeight: resizable ? 260 : 100
    color: Theme.window
    palette: owner.palette

    Component.onCompleted: app.addWindow(dialog)
    onClosing: close => {
        close.accepted = false // the app closes it, once it knows
        dismissed()
    }
}
