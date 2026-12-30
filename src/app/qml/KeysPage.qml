import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Toccata

// Shows every action with its keys, and changes them.
Rectangle {
    id: page

    required property var app
    readonly property var keys: app.keys
    readonly property var rows: { keys.version; return keys.rows(search.text) }
    property int keyIndex: 0 // in the current row; one past the last key adds one
    readonly property var current: rows[list.currentIndex]
    readonly property var currentKey: current ? current.keys[keyIndex] : undefined

    function begin() {
        search.text = ""
        list.currentIndex = 0
        keyIndex = 0
        search.forceActiveFocus()
    }
    function speak() {
        if (!current)
            return
        const key = currentKey ? currentKey.text : qsTr("add a key")
        search.Accessible.announce(current.title + ", " + current.section + ", " + key, Accessible.Assertive)
    }
    function moveRow(by) {
        list.currentIndex = Math.max(0, Math.min(rows.length - 1, list.currentIndex + by))
        keyIndex = 0
        speak()
    }
    function moveKey(by) {
        if (current)
            keyIndex = Math.max(0, Math.min(current.keys.length, keyIndex + by))
        speak()
    }
    function change() {
        if (current)
            keys.change(current.id, currentKey ? currentKey.keys : "")
    }

    // Keeps the place in the list when keys change.
    onRowsChanged: {
        const row = list.currentIndex
        list.model = rows
        list.currentIndex = Math.max(0, Math.min(rows.length - 1, row))
        list.positionViewAtIndex(list.currentIndex, ListView.Contain)
        keyIndex = current ? Math.min(keyIndex, current.keys.length) : 0
    }

    color: Theme.paper

    Accessible.role: Accessible.Dialog
    Accessible.name: qsTr("Change keys")

    MouseArea { anchors.fill: parent }
    Keys.onEscapePressed: app.closeOverlay()

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.px(20)
        anchors.leftMargin: Math.max(Theme.px(20), (page.width - Theme.px(900)) / 2)
        anchors.rightMargin: anchors.leftMargin
        spacing: Theme.px(10)

        Flow {
            Layout.fillWidth: true
            spacing: Theme.px(8)
            Text {
                height: Theme.px(30)
                rightPadding: Theme.px(16)
                verticalAlignment: Text.AlignVCenter
                text: qsTr("Keys")
                color: Theme.ink
                font.pixelSize: Theme.px(24)
                font.bold: true
            }
            Repeater {
                model: page.keys.presets
                TextButton {
                    required property string modelData
                    required property int index
                    text: modelData
                    chosen: page.keys.preset === index
                    onClicked: page.keys.choosePreset(index)
                }
            }
            Item { width: Theme.px(16); height: 1 }
            TextButton { text: qsTr("Import…"); onClicked: page.keys.importKeys() }
            TextButton { text: qsTr("Export…"); onClicked: page.keys.exportKeys() }
            TextButton { text: qsTr("Reset all"); enabled: page.keys.hasChanges; onClicked: page.keys.resetAll() }
            TextButton { text: qsTr("Close (Esc)"); onClicked: page.app.closeOverlay() }
        }
        SearchBox {
            id: search
            objectName: "keySearch"
            Layout.fillWidth: true
            placeholderText: qsTr("Search by name or key")
            onTextEdited: {
                list.currentIndex = 0
                page.keyIndex = 0
                page.speak()
            }
            onAccepted: page.change()
            Keys.onEscapePressed: page.app.closeOverlay()
            Keys.onUpPressed: page.moveRow(-1)
            Keys.onDownPressed: page.moveRow(1)
            Keys.onLeftPressed: page.moveKey(-1)
            Keys.onRightPressed: page.moveKey(1)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_PageDown || event.key === Qt.Key_PageUp) {
                    page.moveRow(event.key === Qt.Key_PageDown ? 10 : -10)
                } else if (event.key === Qt.Key_Delete) {
                    if (page.currentKey)
                        page.keys.remove(page.current.id, page.currentKey.keys)
                } else if (event.key === Qt.Key_Backspace && (event.modifiers & Qt.ControlModifier)) {
                    if (page.current)
                        page.keys.reset(page.current.id)
                } else {
                    return
                }
                event.accepted = true
            }
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            highlightMoveDuration: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                id: entry
                required property var modelData
                required property int index
                readonly property bool isCurrent: ListView.isCurrentItem
                readonly property bool startsSection: index === 0 || page.rows[index - 1]?.section !== modelData.section
                width: list.width - Theme.px(12)
                height: Theme.px(startsSection ? 70 : 36)

                Accessible.role: Accessible.ListItem
                Accessible.name: modelData.title + ", " + (modelData.keys.map(k => k.text).join(", ") || qsTr("no key"))

                Text {
                    visible: entry.startsSection
                    anchors.bottom: row.top
                    anchors.bottomMargin: Theme.px(4)
                    text: entry.modelData.section
                    color: Theme.accent
                    font.pixelSize: Theme.px(14)
                    font.bold: true
                }
                Rectangle {
                    id: row
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: Theme.px(36)
                    radius: entry.isCurrent ? 4 : 0
                    color: entry.isCurrent ? Theme.chosen : "transparent"
                    Rectangle {
                        visible: !entry.isCurrent
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 1
                        color: Theme.edge
                    }
                }
                MouseArea {
                    anchors.fill: row
                    onClicked: {
                        list.currentIndex = entry.index
                        page.keyIndex = 0
                        page.change()
                    }
                }
                RowLayout {
                    anchors.fill: row
                    anchors.leftMargin: Theme.px(10)
                    anchors.rightMargin: Theme.px(10)
                    spacing: Theme.px(6)
                    Text {
                        Layout.fillWidth: true
                        text: entry.modelData.title
                        color: Theme.ink
                        elide: Text.ElideRight
                        font.pixelSize: Theme.px(14)
                    }
                    Text {
                        visible: entry.modelData.keys.length === 0
                        text: qsTr("no key")
                        color: Theme.error
                        font.pixelSize: Theme.px(12)
                    }
                    TextButton {
                        visible: entry.modelData.changed
                        activeFocusOnTab: false
                        implicitHeight: Theme.px(22)
                        text: qsTr("Changed – reset")
                        onClicked: page.keys.reset(entry.modelData.id)
                    }
                    Repeater {
                        model: entry.modelData.keys
                        KeyCap {
                            required property var modelData
                            required property int index
                            text: modelData.text
                            clickable: !modelData.fixed
                            current: entry.isCurrent && page.keyIndex === index
                            onClicked: page.keys.change(entry.modelData.id, modelData.keys)
                        }
                    }
                    KeyCap {
                        text: "+"
                        Accessible.name: qsTr("Add a key for %1").arg(entry.modelData.title)
                        clickable: true
                        current: entry.isCurrent && page.keyIndex === entry.modelData.keys.length
                        onClicked: page.keys.change(entry.modelData.id, "")
                    }
                }
            }
        }
        Text {
            Layout.fillWidth: true
            text: page.rows.length === 0 ? qsTr("Nothing matches.") : page.app.message
            color: page.app.messageIsError ? Theme.error : Theme.ink
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.px(14)
        }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.px(14)
            Repeater {
                model: [["↑ ↓", qsTr("Action")], ["← →", qsTr("Key")], ["Enter", qsTr("Change or add")], ["Delete", qsTr("Remove")],
                        ["Ctrl+Backspace", qsTr("Reset this action")], ["Tab", qsTr("Buttons")], ["Esc", qsTr("Close")]]
                Row {
                    required property var modelData
                    spacing: Theme.px(5)
                    KeyCap { text: parent.modelData[0] }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: parent.modelData[1]
                        color: Theme.quiet
                        font.pixelSize: Theme.px(12)
                    }
                }
            }
        }
    }

    // Waiting for the new keys. The app reads them, so that any key can be used.
    Rectangle {
        anchors.fill: parent
        visible: page.keys.capturing
        color: Theme.highContrast ? "#c0000000" : "#80000000"
        MouseArea { anchors.fill: parent }

        Rectangle {
            id: capture
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height * 0.25
            width: Math.min(Theme.px(460), parent.width - 40)
            height: question.implicitHeight + Theme.px(40)
            radius: 8
            color: Theme.paper
            border.color: Theme.accent
            border.width: 2

            Accessible.role: Accessible.Dialog
            Accessible.name: title.text

            Connections {
                target: page.keys
                function onCaptureChanged() {
                    if (page.keys.capturing)
                        search.Accessible.announce((page.keys.captureKeys || title.text) + ". " + page.keys.captureMessage,
                                                   Accessible.Assertive)
                }
            }

            ColumnLayout {
                id: question
                anchors.centerIn: parent
                width: parent.width - Theme.px(40)
                spacing: Theme.px(12)
                Text {
                    id: title
                    Layout.fillWidth: true
                    text: qsTr("Press the new key for “%1”").arg(page.keys.captureTitle)
                    color: Theme.ink
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.px(16)
                    font.bold: true
                }
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: page.keys.captureKeys || "…"
                    color: Theme.accent
                    font.pixelSize: Theme.px(26)
                    font.bold: true
                }
                Text {
                    Layout.fillWidth: true
                    text: page.keys.captureMessage
                    color: Theme.ink
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.px(14)
                }
                Row {
                    spacing: Theme.px(10)
                    TextButton {
                        enabled: page.keys.canSave
                        activeFocusOnTab: false
                        text: qsTr("Save (Enter)")
                        onClicked: page.keys.saveCapture()
                    }
                    TextButton {
                        activeFocusOnTab: false
                        text: qsTr("Cancel (Esc)")
                        onClicked: page.keys.cancelCapture()
                    }
                }
            }
        }
    }
}
