import QtQuick
import QtQuick.Layouts
import Toccata

// Recovered work, a new score, open, and recent files.
Rectangle {
    id: page

    required property var app

    color: Theme.paper

    onVisibleChanged: if (visible) list.currentIndex = 0

    function speak() {
        const item = app.startItems[list.currentIndex]
        if (item)
            Accessible.announce(item.title + " " + item.detail, Accessible.Assertive)
    }
    Accessible.role: Accessible.List
    Accessible.name: qsTr("Start")
    onActiveFocusChanged: if (activeFocus) speak()

    Keys.onPressed: event => {
        event.accepted = true
        if (event.key === Qt.Key_Down) {
            list.incrementCurrentIndex()
            speak()
        } else if (event.key === Qt.Key_Up) {
            list.decrementCurrentIndex()
            speak()
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            app.activateStartItem(list.currentIndex)
        } else if (event.key === Qt.Key_Delete) {
            app.discardStartItem(list.currentIndex)
        } else {
            const items = app.startItems
            for (let i = 0; i < items.length; ++i) {
                if (items[i].key !== "" && event.key === items[i].key.charCodeAt(0)) {
                    app.activateStartItem(i)
                    return
                }
            }
            event.accepted = false
        }
    }

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(30, parent.height * 0.12)
        width: Math.min(Theme.px(620), parent.width - 60)
        height: parent.height - y - 30
        spacing: Theme.px(14)

        Text {
            text: "Toccata"
            color: Theme.ink
            font.pixelSize: Theme.px(34)
            font.bold: true
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("Version %1. Free software under the GNU GPL 3.0, without warranty.").arg(Qt.application.version)
            color: Theme.quiet
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.px(13)
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: page.app.startItems
            currentIndex: 0
            highlightMoveDuration: 0

            delegate: Rectangle {
                id: entry
                required property var modelData
                required property int index
                width: list.width
                height: modelData.detail === "" ? Theme.px(44) : Theme.px(58)
                radius: 6
                color: ListView.isCurrentItem ? Theme.chosen : "transparent"

                Accessible.role: Accessible.ListItem
                Accessible.name: modelData.title + " " + modelData.detail

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: Theme.px(12)
                    Text {
                        text: entry.ListView.isCurrentItem ? "›" : ""
                        Layout.preferredWidth: Theme.px(8)
                        color: Theme.accent
                        font.pixelSize: Theme.px(18)
                        font.bold: true
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.px(2)
                        Text {
                            Layout.fillWidth: true
                            text: entry.modelData.title
                            color: Theme.ink
                            elide: Text.ElideRight
                            font.pixelSize: Theme.px(16)
                            font.bold: entry.modelData.kind === "recovered"
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: entry.modelData.detail
                            color: Theme.quiet
                            elide: Text.ElideMiddle
                            font.pixelSize: Theme.px(13)
                        }
                    }
                    KeyCap {
                        visible: text !== ""
                        text: entry.modelData.key
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: page.app.activateStartItem(entry.index)
                }
            }
        }
        Text {
            Layout.fillWidth: true
            visible: text !== ""
            text: page.app.message
            color: page.app.messageIsError ? Theme.error : Theme.ink
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.px(14)
        }
        Row {
            spacing: Theme.px(6)
            KeyCap { text: "↑ ↓" }
            Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Choose"); color: Theme.quiet; font.pixelSize: Theme.px(12) }
            KeyCap { text: "Enter" }
            Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Open"); color: Theme.quiet; font.pixelSize: Theme.px(12) }
            KeyCap {
                visible: page.app.startItems.length > 0 && page.app.startItems[0].kind === "recovered"
                text: "Delete"
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: page.app.startItems.length > 0 && page.app.startItems[0].kind === "recovered"
                text: qsTr("Delete recovered work")
                color: Theme.quiet
                font.pixelSize: Theme.px(12)
            }
            Repeater {
                model: page.app.menu.filter(item => item.keys !== "" && ["app.palette", "app.keys"].includes(item.command))
                Row {
                    required property var modelData
                    spacing: Theme.px(6)
                    KeyCap { text: parent.modelData.keys; clickable: true; onClicked: page.app.runAction(parent.modelData.action) }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: parent.modelData.title; color: Theme.quiet; font.pixelSize: Theme.px(12) }
                }
            }
        }
    }
}
