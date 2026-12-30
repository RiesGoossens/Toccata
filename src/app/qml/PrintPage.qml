import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Toccata

// What goes on paper or in a PDF file, with a preview.
Rectangle {
    id: page

    required property var app
    readonly property var printing: app.printing
    property int row: 0
    // A small window has no room for the preview, the title or the hints beside the choices.
    readonly property bool narrow: width < Theme.px(600)
    readonly property bool low: height < Theme.px(460)
    readonly property string note: app.message

    function begin() {
        choices.itemAt(row)?.forceActiveFocus()
    }
    function move(by) {
        row = Math.max(0, Math.min(choices.count - 1, row + by))
        begin()
    }
    function step(index, by) {
        row = index
        printing.step(index, by)
        begin()
        const now = printing.rows[index]
        page.Accessible.announce(now.label + ": " + now.value + ". " + printing.remark, Accessible.Assertive)
    }
    function turn(by) {
        printing.turn(by)
        page.Accessible.announce(printing.pageText, Accessible.Assertive)
    }

    onNoteChanged: if (visible && note !== "") Accessible.announce(note, Accessible.Assertive)
    onVisibleChanged: if (visible) row = 0

    color: Theme.paper

    Accessible.role: Accessible.Dialog
    Accessible.name: qsTr("Print and PDF")

    MouseArea { anchors.fill: parent }

    Keys.onEscapePressed: app.closeOverlay()
    Keys.onUpPressed: move(-1)
    Keys.onDownPressed: move(1)
    Keys.onPressed: event => {
        const plain = !event.isAutoRepeat && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier))
        if (event.key === Qt.Key_PageDown)
            turn(1)
        else if (event.key === Qt.Key_PageUp)
            turn(-1)
        else if (plain && event.key === Qt.Key_S)
            printing.savePdf()
        else if (plain && event.key === Qt.Key_P)
            printing.print()
        else
            return
        event.accepted = true
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: Theme.px(20)
        spacing: Theme.px(24)

        ColumnLayout {
            Layout.fillWidth: page.narrow
            Layout.preferredWidth: Theme.px(380)
            Layout.maximumWidth: page.narrow ? page.width : page.width * 0.5
            Layout.fillHeight: true
            spacing: Theme.px(12)

            Text {
                visible: !page.low
                text: qsTr("Print and PDF")
                color: Theme.ink
                font.pixelSize: Theme.px(24)
                font.bold: true
            }
            Flickable {
                id: scroller
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredHeight: rows.implicitHeight
                Layout.maximumHeight: rows.implicitHeight
                contentHeight: rows.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                clip: true

                function show(item) {
                    contentY = Math.max(0, Math.min(item.y, Math.max(contentY, item.y + item.height - height)))
                }
                onHeightChanged: if (choices.itemAt(page.row)) show(choices.itemAt(page.row))

                ColumnLayout {
                    id: rows
                    width: scroller.width
                    spacing: Theme.px(12)

                    Repeater {
                        id: choices
                        model: 6
                        Rectangle {
                            id: choice
                            required property int index
                            readonly property var entry: page.printing.rows[index]

                            Layout.fillWidth: true
                            implicitHeight: Theme.px(34)
                            radius: 4
                            color: activeFocus ? Theme.chosen : "transparent"
                            border.color: activeFocus ? Theme.accent : Theme.edge
                            border.width: activeFocus ? 2 : 1
                            activeFocusOnTab: true
                            onActiveFocusChanged: if (activeFocus) {
                                page.row = index
                                scroller.show(choice)
                            }

                            Accessible.role: Accessible.SpinBox
                            Accessible.name: entry.label + ": " + entry.value
                            Accessible.onIncreaseAction: page.step(index, 1)
                            Accessible.onDecreaseAction: page.step(index, -1)

                            Keys.onLeftPressed: page.step(index, -1)
                            Keys.onRightPressed: page.step(index, 1)
                            Keys.onSpacePressed: page.step(index, 1)

                            MouseArea {
                                anchors.fill: parent
                                onClicked: choice.forceActiveFocus()
                                onWheel: wheel => page.step(choice.index, wheel.angleDelta.y > 0 ? -1 : 1)
                            }
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.px(10)
                                anchors.rightMargin: Theme.px(6)
                                spacing: Theme.px(6)
                                Text {
                                    text: choice.entry.label
                                    color: Theme.quiet
                                    font.pixelSize: Theme.px(14)
                                    Layout.preferredWidth: Theme.px(90)
                                }
                                KeyCap {
                                    text: "←"
                                    clickable: true
                                    Accessible.name: qsTr("Previous: %1").arg(choice.entry.label)
                                    onClicked: page.step(choice.index, -1)
                                }
                                Text {
                                    objectName: "print-" + choice.entry.id
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: choice.entry.value
                                    elide: Text.ElideMiddle
                                    color: Theme.ink
                                    font.pixelSize: Theme.px(15)
                                    font.bold: true
                                }
                                KeyCap {
                                    text: "→"
                                    clickable: true
                                    Accessible.name: qsTr("Next: %1").arg(choice.entry.label)
                                    onClicked: page.step(choice.index, 1)
                                }
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: page.printing.remark
                        color: Theme.ink
                        wrapMode: Text.WordWrap
                        font.pixelSize: Theme.px(13)
                    }
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.px(8)
                TextButton { text: qsTr("Save as PDF… (S)"); onClicked: page.printing.savePdf() }
                TextButton { text: qsTr("Print (P)"); enabled: page.printing.canPrint; onClicked: page.printing.print() }
                TextButton { text: qsTr("Close (Esc)"); onClicked: page.app.closeOverlay() }
            }
            Text {
                Layout.fillWidth: true
                visible: text !== ""
                text: page.note
                color: page.app.messageIsError ? Theme.error : Theme.ink
                wrapMode: Text.Wrap
                font.pixelSize: Theme.px(14)
            }
            Item { Layout.fillHeight: true; Layout.preferredHeight: 0 }
            Flow {
                visible: !page.low
                Layout.fillWidth: true
                spacing: Theme.px(14)
                Repeater {
                    model: [["↑ ↓", qsTr("Choice")], ["← →", qsTr("Change")], ["Page Up/Down", qsTr("Turn the page")], ["Tab", qsTr("Buttons")]]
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

        ColumnLayout {
            visible: !page.narrow
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.px(8)

            Rectangle {
                id: desk
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.desk
                radius: 4

                PagePreview {
                    id: preview
                    screen: page.printing
                    anchors.centerIn: parent
                    height: Math.floor(Math.min(desk.height - Theme.px(24), (desk.width - Theme.px(24)) / page.printing.paperRatio))
                    width: Math.floor(height * page.printing.paperRatio)
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("Preview, %1").arg(page.printing.pageText)

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -1
                        color: "transparent"
                        border.color: Theme.edge
                    }
                    MouseArea {
                        anchors.fill: parent
                        onWheel: wheel => page.turn(wheel.angleDelta.y > 0 ? -1 : 1)
                    }
                }
            }
            Row {
                Layout.alignment: Qt.AlignHCenter
                spacing: Theme.px(10)
                TextButton {
                    text: "‹"
                    Accessible.name: qsTr("Previous page")
                    enabled: page.printing.page > 0
                    onClicked: page.turn(-1)
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: page.printing.pageText
                    color: Theme.ink
                    font.pixelSize: Theme.px(14)
                }
                TextButton {
                    text: "›"
                    Accessible.name: qsTr("Next page")
                    enabled: page.printing.page < page.printing.pages - 1
                    onClicked: page.turn(1)
                }
            }
        }
    }
}
