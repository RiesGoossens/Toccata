import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Toccata

// What changed in each version, the newest first.
Rectangle {
    id: page

    required property var app
    readonly property var news: app.news

    function begin() {
        sheet.contentY = 0
        sheet.forceActiveFocus()
        // After an update all of it is new; otherwise the list goes back to the first version.
        const shown = app.newsAfterUpdate ? news : news.slice(0, 1)
        Accessible.announce([heading.text].concat(...shown.map(v => [name(v)].concat(v.lines.map(l => plain(l.text))))).join(". "), Accessible.Polite)
    }
    function scroll(by) {
        sheet.contentY = Math.round(Math.max(0, Math.min(sheet.contentHeight - sheet.height, sheet.contentY + by)))
    }
    function name(version) { return qsTr("Version %1").arg(version.version) + (version.title ? ": " + version.title : "") }
    function plain(text) { return text.replace(/\*\*|`/g, "") }
    function styled(text) {
        return text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
                   .replace(/`([^`]+)`/g, '<b><font color="' + Theme.accent + '">$1</font></b>')
                   .replace(/\*\*(.+?)\*\*/g, "<b>$1</b>")
    }

    color: Theme.window

    Accessible.role: Accessible.Dialog
    Accessible.name: heading.text

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.px(20)
            spacing: Theme.px(14)
            Image {
                Layout.preferredWidth: Theme.px(44)
                Layout.preferredHeight: Theme.px(44)
                source: "qrc:/resources/logo/toccata.png"
                sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
                Accessible.ignored: true
            }
            Column {
                Layout.fillWidth: true
                spacing: Theme.px(2)
                Text {
                    id: heading
                    width: parent.width
                    text: page.app.newsAfterUpdate ? qsTr("Toccata is now version %1").arg(Qt.application.version) : qsTr("What’s new in Toccata")
                    color: Theme.ink
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.px(20)
                    font.weight: Font.DemiBold
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                Text {
                    width: parent.width
                    text: page.app.newsAfterUpdate ? qsTr("You find this again under Help. Keys are the standard ones; “All keys” shows yours.")
                                                   : qsTr("Keys are the standard ones; “All keys” shows yours.")
                    color: Theme.quiet
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.px(13)
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
            }
        }

        Flickable {
            id: sheet
            objectName: "news"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: Theme.px(20)
            Layout.rightMargin: Theme.px(6)
            clip: true
            contentHeight: versions.height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { focusPolicy: Qt.NoFocus }

            Keys.onPressed: event => {
                switch (event.key) {
                case Qt.Key_Escape: case Qt.Key_Return: case Qt.Key_Enter: page.app.closeOverlay(); break
                case Qt.Key_Up: page.scroll(-Theme.px(60)); break
                case Qt.Key_Down: page.scroll(Theme.px(60)); break
                case Qt.Key_PageUp: page.scroll(-0.9 * sheet.height); break
                case Qt.Key_PageDown: case Qt.Key_Space: page.scroll(0.9 * sheet.height); break
                case Qt.Key_Home: page.scroll(-sheet.contentHeight); break
                case Qt.Key_End: page.scroll(sheet.contentHeight); break
                default: return
                }
                event.accepted = true
            }

            Column {
                id: versions
                width: sheet.width - Theme.px(14)
                spacing: Theme.px(12)
                bottomPadding: Theme.px(16)
                Repeater {
                    model: page.news
                    Rectangle {
                        id: card
                        required property var modelData
                        width: versions.width
                        height: lines.height
                        radius: Theme.px(6)
                        color: Theme.card
                        border.color: Theme.cardEdge

                        Column {
                            id: lines
                            x: Theme.px(18)
                            width: parent.width - 2 * x
                            topPadding: Theme.px(14)
                            bottomPadding: Theme.px(16)
                            spacing: Theme.px(7)
                            Text {
                                width: parent.width
                                text: page.name(card.modelData)
                                color: Theme.ink
                                wrapMode: Text.WordWrap
                                font.pixelSize: Theme.px(16)
                                font.weight: Font.DemiBold
                                Accessible.role: Accessible.Heading
                                Accessible.name: text
                            }
                            Repeater {
                                model: card.modelData.lines
                                Item {
                                    id: line
                                    required property var modelData
                                    readonly property bool isHeading: modelData.kind === "heading"
                                    readonly property bool isPoint: modelData.kind === "point"
                                    width: lines.width
                                    height: words.y + words.height
                                    Accessible.role: isHeading ? Accessible.Heading : Accessible.StaticText
                                    Accessible.name: page.plain(modelData.text)
                                    Rectangle {
                                        visible: line.isPoint
                                        x: Theme.px(3)
                                        y: Math.round(words.y + (Theme.px(17) - height) / 2)
                                        width: Theme.px(5)
                                        height: width
                                        radius: width / 2
                                        color: Theme.quiet
                                    }
                                    Text {
                                        id: words
                                        x: line.isPoint ? Theme.px(18) : 0
                                        y: line.isHeading ? Theme.px(5) : 0
                                        width: line.width - x
                                        text: page.styled(line.modelData.text)
                                        textFormat: Text.StyledText
                                        color: line.isHeading ? Theme.quiet : Theme.ink
                                        wrapMode: Text.WordWrap
                                        lineHeight: Theme.px(20)
                                        lineHeightMode: Text.FixedHeight
                                        font.pixelSize: Theme.px(line.isHeading ? 13 : 14)
                                        font.weight: line.isHeading ? Font.DemiBold : Font.Normal
                                        Accessible.ignored: true
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        DialogButtons {
            Layout.fillWidth: true
            buttons: [{ label: qsTr("Close"), key: "Esc" }]
            onChosen: page.app.closeOverlay()
        }
    }
}
