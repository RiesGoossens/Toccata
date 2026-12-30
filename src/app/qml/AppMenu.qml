import QtQuick
import QtQuick.Controls.Basic
import Toccata

// A menu made from the app's list, with menus inside it.
Menu {
    id: menu

    required property var app
    required property var items

    property list<QtObject> entries

    Component {
        id: entryMaker
        MenuEntry {
            app: menu.app
            Keys.onUpPressed: menu.step(menu.currentIndex, -1)
            Keys.onDownPressed: menu.step(menu.currentIndex, 1)
        }
    }
    Component { id: lineMaker; MenuSeparator { padding: Theme.px(4); contentItem: Rectangle { implicitHeight: 1; color: Theme.edge } } }

    Component.onCompleted: {
        for (const item of items) {
            if (item.place !== undefined) {
                const entry = entryMaker.createObject(menu.contentItem, { place: item.place })
                entries.push(entry)
                addItem(entry)
            } else if (item.items !== undefined) {
                addMenu(Qt.createComponent("AppMenu.qml").createObject(menu, { app: app, items: item.items, title: item.title }))
            } else {
                addItem(lineMaker.createObject(menu.contentItem))
            }
        }
    }
    // The next item that can be chosen from a place on, around the ends. Without this, going up from the
    // first item would close the menu.
    function step(from, by) {
        for (let i = 1; i <= count; ++i) {
            const next = (from + by * i + count * i) % count
            const item = itemAt(next)
            if (item instanceof MenuItem && item.enabled) {
                currentIndex = next
                return
            }
        }
    }
    onOpened: if (currentIndex < 0) step(-1, 1)

    onAboutToShow: {
        app.menuOpen = true
        for (const entry of entries)
            entry.look()
    }

    implicitWidth: Theme.px(330) + 2 * padding
    margins: 4 // stays inside a small window, and scrolls there
    padding: Theme.px(4)
    background: Rectangle {
        implicitWidth: Theme.px(200)
        color: Theme.card
        border.color: Theme.cardEdge
        radius: Theme.px(8)
    }
    // For a menu inside this one.
    delegate: MenuItem {
        id: opener
        Keys.onUpPressed: menu.step(menu.currentIndex, -1)
        Keys.onDownPressed: menu.step(menu.currentIndex, 1)
        implicitWidth: Theme.px(330)
        implicitHeight: Theme.px(30)
        padding: 0
        leftPadding: Theme.px(32)
        font.pixelSize: Theme.px(13)
        palette.windowText: Theme.ink
        arrow: Text {
            x: opener.width - width - Theme.px(12)
            anchors.verticalCenter: parent.verticalCenter
            text: "›"
            color: Theme.quiet
            font.pixelSize: Theme.px(16)
            Accessible.ignored: true
        }
        background: Rectangle {
            color: opener.highlighted ? Theme.chosen : "transparent"
            radius: Theme.px(4)
            border.width: opener.highlighted && Theme.highContrast ? 1 : 0
            border.color: Theme.accent
        }
    }
}
