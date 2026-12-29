import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Toccata

// All keys on one page, as the user has set them.
Rectangle {
    id: page

    required property var app
    readonly property var columns: {
        app.keys.version
        return app.keys.columns(search.text, Math.max(1, Math.floor(sheet.width / Theme.px(360))))
    }

    function begin() {
        search.text = ""
        sheet.contentY = 0
        search.forceActiveFocus()
    }
    function scroll(by) {
        sheet.contentY = Math.max(0, Math.min(sheet.contentHeight - sheet.height, sheet.contentY + by))
    }

    color: Theme.paper

    Accessible.role: Accessible.Dialog
    Accessible.name: qsTr("Cheat sheet")

    MouseArea { anchors.fill: parent }
    Keys.onEscapePressed: app.closeOverlay()

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.px(20)
        spacing: Theme.px(10)

        Flow {
            Layout.fillWidth: true
            spacing: Theme.px(8)
            Text {
                height: Theme.px(28)
                rightPadding: Theme.px(16)
                verticalAlignment: Text.AlignVCenter
                text: qsTr("All keys")
                color: Theme.ink
                font.pixelSize: Theme.px(24)
                font.bold: true
            }
            TextButton { text: qsTr("Save as PDF to print… (Ctrl+P)"); onClicked: page.app.keys.printSheet() }
            TextButton { text: qsTr("Change keys"); onClicked: page.app.runCommand("app.keys") }
            TextButton { text: qsTr("Close (Esc)"); onClicked: page.app.closeOverlay() }
        }
        SearchBox {
            id: search
            objectName: "sheetSearch"
            Layout.fillWidth: true
            placeholderText: qsTr("Search by name or key")
            onTextEdited: {
                sheet.contentY = 0
                const lines = [].concat(...page.columns).filter(line => line.title)
                Accessible.announce(lines.length === 0 ? qsTr("Nothing found")
                                                       : lines.slice(0, 3).map(l => l.title + ": " + l.keys.join(", ")).join(". "),
                                    Accessible.Assertive)
            }
            Keys.onEscapePressed: page.app.closeOverlay()
            Keys.onUpPressed: page.scroll(-Theme.px(60))
            Keys.onDownPressed: page.scroll(Theme.px(60))
            Keys.onPressed: event => {
                if (event.key === Qt.Key_PageDown || event.key === Qt.Key_PageUp)
                    page.scroll((event.key === Qt.Key_PageDown ? 0.9 : -0.9) * sheet.height)
                else if (event.key === Qt.Key_P && (event.modifiers & Qt.ControlModifier))
                    page.app.keys.printSheet()
                else
                    return
                event.accepted = true
            }
        }
        Flickable {
            id: sheet
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentHeight: lines.height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            Row {
                id: lines
                spacing: Theme.px(24)
                Repeater {
                    model: page.columns
                    Column {
                        id: column
                        required property var modelData
                        width: (sheet.width - Theme.px(12) - (page.columns.length - 1) * lines.spacing) / page.columns.length
                        Repeater {
                            model: column.modelData
                            Item {
                                id: line
                                required property var modelData
                                width: column.width
                                height: Theme.px(modelData.section ? 30 : 22)
                                Accessible.role: Accessible.StaticText
                                Accessible.name: modelData.section ?? modelData.title + ": " + modelData.keys.join(", ")
                                Text {
                                    visible: !!line.modelData.section
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: Theme.px(3)
                                    text: line.modelData.section ?? ""
                                    color: Theme.accent
                                    font.pixelSize: Theme.px(14)
                                    font.bold: true
                                    Accessible.ignored: true
                                }
                                Text {
                                    anchors.left: parent.left
                                    anchors.right: caps.left
                                    anchors.rightMargin: Theme.px(8)
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: line.modelData.title ?? ""
                                    color: Theme.ink
                                    elide: Text.ElideRight
                                    font.pixelSize: Theme.px(13)
                                    Accessible.ignored: true
                                }
                                Row {
                                    id: caps
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: Theme.px(4)
                                    Repeater {
                                        model: line.modelData.keys ?? []
                                        KeyCap {
                                            required property string modelData
                                            text: modelData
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
            text: page.columns.length === 0 ? qsTr("Nothing matches.") : page.app.message
            color: page.app.messageIsError ? Theme.error : Theme.ink
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.px(14)
        }
    }
}
