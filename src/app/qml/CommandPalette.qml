import QtQuick
import QtQuick.Layouts
import Toccata

// Search for a command by name and run it.
Rectangle {
    id: finder

    required property var app
    property var items: []

    function begin() {
        search.text = ""
        refresh()
        search.forceActiveFocus()
    }
    function refresh() {
        items = app.paletteItems(search.text)
        list.currentIndex = 0
        list.positionViewAtBeginning()
        speak()
    }
    function speak() {
        const item = items[list.currentIndex]
        search.Accessible.announce(item ? item.title + ", " + (item.reason || item.keys.join(", ")) : qsTr("Nothing found"),
                                   Accessible.Assertive)
    }
    function move(by) {
        list.currentIndex = Math.max(0, Math.min(items.length - 1, list.currentIndex + by))
        speak()
    }
    function run(index) {
        if (items[index])
            app.runAction(items[index].action)
    }

    width: Math.min(Theme.px(620), parent.width - 40)
    height: Math.min(content.implicitHeight + Theme.px(12) + footer.height, parent.height - y - 20)
    radius: 8
    color: Theme.paper
    border.color: Theme.accent
    border.width: 2

    Accessible.role: Accessible.Dialog
    Accessible.name: qsTr("All commands")

    MouseArea { anchors.fill: parent }

    ColumnLayout {
        id: content
        anchors.fill: parent
        anchors.margins: Theme.px(12)
        anchors.bottomMargin: footer.height
        spacing: Theme.px(8)

        SearchBox {
            id: search
            objectName: "paletteSearch"
            Layout.fillWidth: true
            placeholderText: qsTr("Search all commands")
            onTextEdited: finder.refresh()
            onAccepted: finder.run(list.currentIndex)
            Keys.onEscapePressed: finder.app.closeOverlay()
            Keys.onUpPressed: finder.move(-1)
            Keys.onDownPressed: finder.move(1)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_PageDown || event.key === Qt.Key_PageUp) {
                    event.accepted = true
                    finder.move(event.key === Qt.Key_PageDown ? 8 : -8)
                }
            }
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            implicitHeight: Theme.px(34) * Math.min(12, Math.max(1, finder.items.length))
            clip: true
            model: finder.items
            highlightMoveDuration: 0
            boundsBehavior: Flickable.StopAtBounds

            delegate: Rectangle {
                id: entry
                required property var modelData
                required property int index
                width: list.width
                height: Theme.px(34)
                radius: Theme.px(5)
                color: ListView.isCurrentItem ? Theme.chosen : "transparent"

                Accessible.role: Accessible.ListItem
                Accessible.name: modelData.title + " " + (modelData.reason || modelData.keys.join(", "))
                Accessible.onPressAction: finder.run(index)

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.px(10)
                    anchors.rightMargin: Theme.px(10)
                    spacing: Theme.px(6)
                    Text {
                        text: entry.modelData.title
                        color: entry.modelData.reason ? Theme.quiet : Theme.ink
                        font.pixelSize: Theme.px(14)
                        font.italic: !!entry.modelData.reason
                    }
                    Text {
                        Layout.fillWidth: true
                        text: entry.modelData.reason
                        color: Theme.quiet
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignRight
                        font.pixelSize: Theme.px(12)
                    }
                    Text {
                        visible: entry.modelData.keys.length === 0 && !entry.modelData.reason
                        text: qsTr("no key yet")
                        color: Theme.quiet
                        font.pixelSize: Theme.px(12)
                    }
                    Repeater {
                        model: entry.modelData.keys
                        KeyCap {
                            required property string modelData
                            text: modelData
                        }
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: finder.run(entry.index)
                }
            }
        }
        Text {
            visible: finder.items.length === 0
            text: qsTr("No command matches.")
            color: Theme.error
            font.pixelSize: Theme.px(13)
        }
    }

    Rectangle {
        id: footer
        x: 2
        y: parent.height - height - 2
        width: parent.width - 4
        height: Theme.px(36)
        radius: 6
        color: Theme.toolbar
        Row {
            x: Theme.px(18)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.px(16)
            Repeater {
                model: [["↑ ↓", qsTr("Choose")], ["Enter", qsTr("Run")], ["Esc", qsTr("Close")]]
                Row {
                    required property var modelData
                    spacing: Theme.px(6)
                    KeyCap { text: parent.modelData[0] }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: parent.modelData[1]; color: Theme.quiet; font.pixelSize: Theme.px(12) }
                }
            }
        }
    }
}
