import QtQuick
import QtQuick.Layouts
import QtQuick.Window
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

    // In a narrow window the logo stands above the list instead of beside it.
    readonly property bool narrow: width < Theme.px(760)
    // A low one has room only for the list.
    readonly property bool low: height < Theme.px(480)

    Rectangle {
        id: side
        visible: !(page.narrow && page.low)
        width: page.narrow ? parent.width : Math.round(parent.width * 0.34)
        height: !visible ? 0 : page.narrow ? about.implicitHeight + Theme.px(24) : parent.height
        color: Theme.toolbar

        Rectangle {
            x: page.narrow ? 0 : parent.width - 1
            y: page.narrow ? parent.height - 1 : 0
            width: page.narrow ? parent.width : 1
            height: page.narrow ? 1 : parent.height
            color: Theme.edge
        }
        GridLayout {
            id: about
            x: page.narrow ? Theme.px(20) : Theme.px(40)
            width: parent.width - 2 * x
            anchors.verticalCenter: parent.verticalCenter
            columns: page.narrow ? 2 : 1
            columnSpacing: Theme.px(16)
            rowSpacing: Theme.px(16)

            Image {
                Layout.rowSpan: page.narrow ? 2 : 1
                Layout.preferredWidth: Theme.px(page.narrow ? 52 : 116)
                Layout.preferredHeight: Layout.preferredWidth
                source: "qrc:/resources/logo/toccata.png"
                sourceSize: Qt.size(Layout.preferredWidth * Screen.devicePixelRatio, Layout.preferredWidth * Screen.devicePixelRatio)
                Accessible.ignored: true
            }
            Text {
                Layout.fillWidth: true
                text: "Toccata"
                color: Theme.ink
                font.pixelSize: Theme.px(page.narrow ? 28 : 46)
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 12
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                visible: !page.narrow
                text: qsTr("Write music as fast as you can think it.")
                color: Theme.quiet
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.px(18)
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("Version %1. Free software under the GNU GPL 3.0, without warranty.").arg(Qt.application.version)
                color: Theme.quiet
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.px(12)
            }
        }
    }

    ColumnLayout {
        readonly property real room: page.width - (page.narrow ? 0 : side.width)
        x: (page.narrow ? 0 : side.width) + (room - width) / 2
        y: page.narrow ? side.height + Theme.px(12) : Math.max(24, Math.min(parent.height * 0.18, (parent.height - list.contentHeight - Theme.px(110)) / 2))
        width: Math.min(Theme.px(660), room - Theme.px(40))
        height: parent.height - y - Theme.px(16)
        spacing: Theme.px(12)

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: page.app.startItems
            currentIndex: 0
            highlightMoveDuration: 0

            delegate: Item {
                id: entry
                required property var modelData
                required property int index
                readonly property bool isRecent: modelData.kind === "recent"
                readonly property bool startsRecent: isRecent && page.app.startItems[index - 1]?.kind !== "recent"
                width: list.width
                height: box.height + (startsRecent ? recent.height : 0) + (isRecent ? 0 : Theme.px(10))

                Accessible.role: Accessible.ListItem
                Accessible.name: modelData.title + " " + modelData.detail

                Text {
                    id: recent
                    visible: entry.startsRecent
                    height: Theme.px(34)
                    verticalAlignment: Text.AlignVCenter
                    text: qsTr("Recent")
                    color: Theme.quiet
                    font.pixelSize: Theme.px(13)
                    font.bold: true
                }
                Rectangle {
                    id: box
                    y: entry.startsRecent ? recent.height : 0
                    width: parent.width
                    height: entry.modelData.detail === "" ? Theme.px(48) : Theme.px(58)
                    radius: entry.isRecent && !entry.ListView.isCurrentItem ? 0 : Theme.px(7)
                    color: entry.ListView.isCurrentItem ? Theme.chosen : "transparent"
                    border.width: entry.isRecent && !entry.ListView.isCurrentItem ? 0 : 1
                    border.color: entry.ListView.isCurrentItem ? Theme.accent : Theme.edge

                    Rectangle {
                        visible: entry.isRecent && !entry.ListView.isCurrentItem
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 1
                        color: Theme.edge
                    }
                }
                RowLayout {
                    anchors.fill: box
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
                            font.bold: entry.modelData.kind.startsWith("recover")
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
                    anchors.fill: box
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
        Flow {
            visible: !page.low
            Layout.fillWidth: true
            spacing: Theme.px(14)
            Repeater {
                model: [["↑ ↓", qsTr("Choose")], ["Enter", qsTr("Open")]].concat(
                    page.app.startItems[0]?.kind.startsWith("recover") ? [["Delete", qsTr("Delete recovered work")]] : [])
                Row {
                    required property var modelData
                    spacing: Theme.px(6)
                    KeyCap { text: parent.modelData[0] }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: parent.modelData[1]; color: Theme.quiet; font.pixelSize: Theme.px(12) }
                }
            }
            Repeater {
                model: page.app.startKeys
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
