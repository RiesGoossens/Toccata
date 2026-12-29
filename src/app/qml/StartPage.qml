import QtQuick
import QtQuick.Layouts
import "Style.js" as Style

// Recovered work, a new score, open, and recent files.
Rectangle {
    id: page

    required property var app

    color: "white"

    onVisibleChanged: if (visible) list.currentIndex = 0

    Keys.onPressed: event => {
        event.accepted = true
        if (event.key === Qt.Key_Down) {
            list.incrementCurrentIndex()
        } else if (event.key === Qt.Key_Up) {
            list.decrementCurrentIndex()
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
        width: Math.min(620, parent.width - 60)
        height: parent.height - y - 30
        spacing: 14

        Text {
            text: "Toccata"
            color: Style.ink
            font.pixelSize: 34
            font.bold: true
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
                height: modelData.detail === "" ? 44 : 58
                radius: 6
                color: ListView.isCurrentItem ? Style.chosen : "transparent"

                Accessible.role: Accessible.ListItem
                Accessible.name: modelData.title + " " + modelData.detail

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 12
                    Text {
                        text: entry.ListView.isCurrentItem ? "›" : ""
                        Layout.preferredWidth: 8
                        color: Style.accent
                        font.pixelSize: 18
                        font.bold: true
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            Layout.fillWidth: true
                            text: entry.modelData.title
                            color: Style.ink
                            elide: Text.ElideRight
                            font.pixelSize: 16
                            font.bold: entry.modelData.kind === "recovered"
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: entry.modelData.detail
                            color: Style.quiet
                            elide: Text.ElideMiddle
                            font.pixelSize: 13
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
            color: page.app.messageIsError ? Style.error : Style.ink
            wrapMode: Text.WordWrap
            font.pixelSize: 14
        }
        Row {
            spacing: 6
            KeyCap { text: "↑ ↓" }
            Text { text: qsTr("Choose"); color: Style.quiet; font.pixelSize: 12 }
            KeyCap { text: "Enter" }
            Text { text: qsTr("Open"); color: Style.quiet; font.pixelSize: 12 }
            KeyCap {
                visible: page.app.startItems.length > 0 && page.app.startItems[0].kind === "recovered"
                text: "Delete"
            }
            Text {
                visible: page.app.startItems.length > 0 && page.app.startItems[0].kind === "recovered"
                text: qsTr("Delete recovered work")
                color: Style.quiet
                font.pixelSize: 12
            }
        }
    }
}
