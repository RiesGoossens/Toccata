import QtQuick
import QtQuick.Controls.Basic
import Toccata

// The open scores. Like the toolbars, it never takes the keyboard from the score.
Rectangle {
    id: strip

    required property var app
    readonly property int count: app.tabs.length
    readonly property real gap: Theme.px(8)
    readonly property real most: Theme.px(240)
    readonly property real least: Theme.px(120)
    // Many tabs become narrower first; then the strip scrolls.
    readonly property real room: width - gap - add.width - Theme.px(12)
    readonly property real share: Math.max(least, Math.min(most, Math.floor(room / Math.max(1, count))))

    implicitHeight: Theme.px(36)
    color: Theme.tabs

    Accessible.role: Accessible.PageTabList
    Accessible.name: qsTr("Open scores")

    // Brings the tab that is shown into view.
    function follow() {
        const tab = tabs.itemAt(app.currentTab)
        if (!tab)
            return
        // As little as possible: up to its right end, but its left end counts most.
        const x = Math.min(Math.max(scroller.contentX, tab.x + tab.width - scroller.width), tab.x)
        scroller.contentX = Math.max(0, Math.min(x, scroller.contentWidth - scroller.width))
    }
    readonly property int current: app.currentTab
    onCurrentChanged: Qt.callLater(follow)
    onWidthChanged: Qt.callLater(follow)

    Flickable {
        id: scroller
        x: strip.gap
        width: Math.min(contentWidth, strip.room)
        height: parent.height
        contentWidth: row.width
        onContentWidthChanged: Qt.callLater(strip.follow)
        interactive: false
        clip: true

        Row {
            id: row
            y: Theme.px(5)
            height: parent.height - y
            Repeater {
                id: tabs
                model: strip.count
                Rectangle {
                    id: tab
                    required property int index
                    readonly property var entry: strip.app.tabs[index] ?? ({})
                    readonly property bool shown: index === strip.app.currentTab
                    objectName: "tab"

                    width: Math.min(strip.share, name.implicitWidth + dot.width + close.width + Theme.px(28))
                    height: row.height
                    topLeftRadius: Theme.px(7)
                    topRightRadius: Theme.px(7)
                    color: shown ? Theme.paper : mouse.containsMouse || close.hovered ? Theme.chosen : "transparent"
                    border.width: shown && Theme.highContrast ? 1 : 0
                    border.color: Theme.accent

                    Accessible.role: Accessible.PageTab
                    Accessible.name: (entry.name ?? "") + (entry.unsaved ? qsTr(", not saved") : "")
                    Accessible.description: entry.detail ?? ""
                    Accessible.selected: shown
                    Accessible.onPressAction: strip.app.showTab(entry.id)

                    MouseArea {
                        id: mouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                        // Tabs react when the button goes down, as in browsers. Closing waits for the click.
                        onPressed: event => {
                            if (event.button === Qt.LeftButton)
                                strip.app.showTab(tab.entry.id)
                        }
                        onClicked: event => {
                            if (event.button === Qt.MiddleButton)
                                strip.app.closeTab(tab.entry.id)
                        }
                    }
                    Text {
                        id: name
                        x: Theme.px(12)
                        width: Math.min(implicitWidth, tab.width - dot.width - close.width - Theme.px(28))
                        anchors.verticalCenter: parent.verticalCenter
                        text: tab.entry.name ?? ""
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: tab.shown ? Theme.ink : Theme.quiet
                        font.pixelSize: Theme.px(13)
                        Accessible.ignored: true
                    }
                    Rectangle { // not saved
                        id: dot
                        objectName: "unsaved"
                        visible: !!tab.entry.unsaved
                        anchors { left: name.right; leftMargin: Theme.px(6); verticalCenter: parent.verticalCenter }
                        width: Theme.px(7) // keeps its place, so that the tabs do not move at the first note
                        height: width
                        radius: width / 2
                        color: Theme.accent
                    }
                    Rectangle {
                        id: close
                        objectName: "closeTab"
                        readonly property alias hovered: closeMouse.containsMouse
                        anchors { right: parent.right; rightMargin: Theme.px(5); verticalCenter: parent.verticalCenter }
                        width: Theme.px(22)
                        height: width
                        radius: Theme.px(4)
                        color: hovered ? Theme.cap : "transparent"
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Close %1").arg(tab.entry.name ?? "")
                        Accessible.onPressAction: strip.app.closeTab(tab.entry.id)
                        ToolIcon {
                            anchors.centerIn: parent
                            width: Theme.px(14)
                            height: width
                            name: "close"
                            color: tab.shown || close.hovered ? Theme.ink : Theme.quiet
                        }
                        MouseArea {
                            id: closeMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: strip.app.closeTab(tab.entry.id)
                        }
                    }
                    ToolTip {
                        visible: mouse.containsMouse && !mouse.pressed
                        delay: 600
                        y: tab.height + 4
                        font.pixelSize: Theme.px(12)
                        text: (tab.entry.name ?? "") + "\n" + (tab.entry.detail ?? "")
                    }
                }
            }
        }
    }
    BarButton {
        id: add
        objectName: "addTab"
        x: scroller.x + scroller.width + Theme.px(4)
        anchors.verticalCenter: parent.verticalCenter
        implicitHeight: Theme.px(26)
        implicitWidth: Theme.px(30)
        app: strip.app
        icon: "add"
        iconSize: 16
        captioned: false
        entry: strip.app.bar.file_new
    }
    MouseArea { // the wheel moves along the tabs
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        onWheel: wheel => {
            const by = wheel.angleDelta.y || wheel.angleDelta.x
            scroller.contentX = Math.max(0, Math.min(scroller.contentX - by / 2, scroller.contentWidth - scroller.width))
        }
    }
}
