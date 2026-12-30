import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Toccata

// All settings, each on its own card. They work at once, so there is nothing to confirm.
FocusScope {
    id: page

    required property var app
    readonly property var rows: app.preferences
    property int row: 0

    function begin() { cards.itemAt(row)?.forceActiveFocus() }
    function move(by) {
        row = Math.max(0, Math.min(cards.count - 1, row + by))
        begin()
    }
    function choose(index, option) {
        const entry = rows[index]
        const next = Math.max(0, Math.min(entry.options.length - 1, option))
        if (next !== entry.chosen)
            app.changePreference(entry.id, next)
        const now = rows[index]
        Accessible.announce(now.title + ": " + now.options[now.chosen], Accessible.Assertive)
    }

    Accessible.role: Accessible.Dialog
    Accessible.name: qsTr("Preferences")

    Keys.onEscapePressed: app.closeOverlay()
    Keys.onUpPressed: move(-1)
    Keys.onDownPressed: move(1)

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.px(20)
        spacing: Theme.px(12)

        Flickable {
            id: scroller
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: list.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            ScrollBar.vertical: ScrollBar { focusPolicy: Qt.NoFocus }

            function show(item) {
                const top = item.y
                contentY = Math.max(0, Math.min(top, Math.max(contentY, top + item.height - height)))
            }

            Column {
                id: list
                width: scroller.width - (scroller.contentHeight > scroller.height ? Theme.px(12) : 0)
                spacing: Theme.px(4)

                Repeater {
                    id: cards
                    model: page.rows.length // stays the same, so that the focus does too
                    FocusScope {
                        id: place
                        required property int index
                        readonly property var entry: page.rows[index]
                        readonly property bool startsSection: index === 0 || page.rows[index - 1].section !== entry.section
                        readonly property bool isSwitch: entry.options.length === 2 && entry.options[1] === qsTr("On")

                        width: list.width
                        height: card.height + (startsSection ? heading.height : 0)
                        activeFocusOnTab: true
                        onActiveFocusChanged: if (activeFocus) {
                            page.row = index
                            scroller.show(place)
                        }

                        Accessible.role: isSwitch ? Accessible.CheckBox : Accessible.ComboBox
                        Accessible.name: isSwitch ? entry.title : entry.title + ": " + entry.options[entry.chosen]
                        Accessible.description: entry.detail
                        Accessible.checkable: isSwitch
                        Accessible.checked: isSwitch && entry.chosen === 1
                        Accessible.onPressAction: page.choose(index, (entry.chosen + 1) % entry.options.length)

                        Keys.onLeftPressed: page.choose(index, entry.chosen - 1)
                        Keys.onRightPressed: page.choose(index, entry.chosen + 1)
                        Keys.onSpacePressed: page.choose(index, (entry.chosen + 1) % entry.options.length)

                        Text {
                            id: heading
                            visible: place.startsSection
                            height: Theme.px(place.index === 0 ? 30 : 42)
                            verticalAlignment: Text.AlignBottom
                            bottomPadding: Theme.px(8)
                            text: place.entry.section
                            color: Theme.ink
                            font.pixelSize: Theme.px(14)
                            font.weight: Font.DemiBold
                        }
                        Rectangle {
                            id: card
                            y: place.startsSection ? heading.height : 0
                            width: parent.width
                            height: line.implicitHeight + Theme.px(24)
                            radius: Theme.px(4)
                            color: Theme.card
                            border.color: place.activeFocus ? Theme.accent : Theme.cardEdge
                            border.width: place.activeFocus ? 2 : 1

                            MouseArea { anchors.fill: parent; onClicked: place.forceActiveFocus() }

                            GridLayout {
                                id: line
                                x: Theme.px(16)
                                width: parent.width - 2 * x
                                anchors.verticalCenter: parent.verticalCenter
                                // The choices go below the name when there is no room beside it.
                                columns: width > Theme.px(200) + options.implicitWidth ? 2 : 1
                                columnSpacing: Theme.px(16)
                                rowSpacing: Theme.px(8)

                                Column {
                                    Layout.fillWidth: true
                                    spacing: Theme.px(2)
                                    Text {
                                        width: parent.width
                                        text: place.entry.title
                                        color: Theme.ink
                                        wrapMode: Text.WordWrap
                                        font.pixelSize: Theme.px(14)
                                        Accessible.ignored: true
                                    }
                                    Text {
                                        width: parent.width
                                        visible: text !== ""
                                        text: place.entry.detail
                                        color: Theme.quiet
                                        wrapMode: Text.WordWrap
                                        font.pixelSize: Theme.px(12)
                                        Accessible.ignored: true
                                    }
                                }
                                Row {
                                    id: options
                                    spacing: Theme.px(4)
                                    Repeater {
                                        model: place.isSwitch ? 0 : place.entry.options
                                        TextButton {
                                            required property string modelData
                                            required property int index
                                            objectName: place.entry.id + "-" + index
                                            text: modelData
                                            chosen: place.entry.chosen === index
                                            activeFocusOnTab: false // the arrow keys choose
                                            Accessible.role: Accessible.RadioButton
                                            onClicked: {
                                                place.forceActiveFocus()
                                                page.choose(place.index, index)
                                            }
                                        }
                                    }
                                    Text {
                                        visible: place.isSwitch
                                        height: Theme.px(32)
                                        rightPadding: Theme.px(6)
                                        verticalAlignment: Text.AlignVCenter
                                        text: place.entry.options[place.entry.chosen]
                                        color: Theme.ink
                                        font.pixelSize: Theme.px(13)
                                        Accessible.ignored: true
                                    }
                                    Rectangle { // the switch
                                        objectName: place.entry.id + "-switch"
                                        readonly property bool on: place.entry.chosen === 1
                                        visible: place.isSwitch
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: Theme.px(40)
                                        height: Theme.px(20)
                                        radius: height / 2
                                        color: on ? Theme.accent : "transparent"
                                        border.color: on ? Theme.accent : Theme.quiet
                                        Rectangle {
                                            anchors.verticalCenter: parent.verticalCenter
                                            x: parent.on ? parent.width - width - Theme.px(4) : Theme.px(4)
                                            width: Theme.px(12)
                                            height: width
                                            radius: width / 2
                                            color: parent.on ? Theme.paper : Theme.quiet
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            anchors.margins: -Theme.px(6)
                                            onClicked: {
                                                place.forceActiveFocus()
                                                page.choose(place.index, parent.on ? 0 : 1)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        Text {
            Layout.fillWidth: true
            visible: text !== ""
            text: page.app.message
            color: page.app.messageIsError ? Theme.error : Theme.ink
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.px(13)
        }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.px(14)
            TextButton { text: qsTr("Change keys…"); onClicked: page.app.runCommand("app.keys") }
            Repeater {
                model: [["↑ ↓", qsTr("Setting")], ["← →", qsTr("Change")], ["Tab", qsTr("Next")], ["Esc", qsTr("Close")]]
                Row {
                    required property var modelData
                    height: Theme.px(32)
                    spacing: Theme.px(5)
                    KeyCap { anchors.verticalCenter: parent.verticalCenter; text: parent.modelData[0] }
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
}
