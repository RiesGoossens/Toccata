import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// Enter goes to the next field, and at the end creates the score. Every field has a default.
Rectangle {
    id: page

    required property var app

    property var chosen: []
    property var problem: ({})
    readonly property var fields: [titleField, composerField, instrumentField, keyField, timeField, tempoField, barsField]

    color: "white"

    function begin() {
        titleField.text = ""
        composerField.text = ""
        instrumentField.text = ""
        chosen = []
        problem = {}
        keyField.text = "C"
        timeField.text = "4/4"
        tempoField.text = "100"
        barsField.text = "16"
        titleField.forceActiveFocus()
    }

    function next(field) {
        const i = fields.indexOf(field)
        if (i === fields.length - 1) {
            create()
        } else {
            fields[i + 1].forceActiveFocus()
            fields[i + 1].selectAll()
        }
    }

    function create() {
        const ids = chosen.length > 0 ? chosen.map(c => c.id) : ["violin", "viola"]
        problem = app.createScore({
            title: titleField.text, composer: composerField.text, instruments: ids, key: keyField.text,
            time: timeField.text, tempo: tempoField.text, bars: barsField.text
        })
        const wrong = {instruments: instrumentField, key: keyField, time: timeField, tempo: tempoField, bars: barsField}[problem.field]
        if (wrong) {
            wrong.forceActiveFocus()
            wrong.selectAll()
        }
    }

    function add(instrument) {
        chosen = chosen.concat([instrument])
        instrumentField.text = ""
        suggestions.chosen = 0
    }

    component Field: TextField {
        id: field
        property string label
        Layout.fillWidth: true
        font.pixelSize: 15
        color: Style.ink
        placeholderTextColor: Style.quiet
        selectByMouse: true
        Accessible.name: label
        onAccepted: page.next(field)
    }
    component Caption: Text {
        color: Style.quiet
        font.pixelSize: 14
        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
    }

    Keys.onEscapePressed: app.cancelNewScore()
    Keys.onPressed: event => {
        if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && (event.modifiers & Qt.ControlModifier)) {
            event.accepted = true
            create()
        }
    }

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(20, parent.height * 0.06)
        width: Math.min(620, parent.width - 60)
        spacing: 14

        Text {
            text: qsTr("New score")
            color: Style.ink
            font.pixelSize: 26
            font.bold: true
        }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 14
            rowSpacing: 10

            Caption { text: qsTr("Title") }
            Field { id: titleField; objectName: "newTitle"; label: qsTr("Title"); placeholderText: qsTr("Untitled") }
            Caption { text: qsTr("Composer") }
            Field { id: composerField; label: qsTr("Composer") }

            Caption { text: qsTr("Instruments") }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                Flow {
                    Layout.fillWidth: true
                    visible: page.chosen.length > 0
                    spacing: 6
                    Repeater {
                        model: page.chosen
                        Rectangle {
                            required property var modelData
                            required property int index
                            width: name.implicitWidth + 16
                            height: 26
                            radius: 13
                            color: Style.chosen
                            Text {
                                id: name
                                anchors.centerIn: parent
                                text: parent.modelData.name
                                color: Style.ink
                                font.pixelSize: 13
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: page.chosen = page.chosen.filter((c, i) => i !== parent.index)
                            }
                        }
                    }
                }
                Field {
                    id: instrumentField
                    label: qsTr("Instruments")
                    placeholderText: page.chosen.length > 0
                        ? qsTr("Add another, or Enter to go on")
                        : qsTr("Type to search. Enter alone takes Violin and Viola")
                    onTextEdited: suggestions.chosen = 0
                    onAccepted: {
                        // The general handler moves on; stay here while adding instruments.
                    }
                    Keys.onPressed: event => {
                        const enter = event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                        if (enter && (event.modifiers & Qt.ControlModifier))
                            return
                        event.accepted = true
                        if (enter && text !== "") {
                            if (suggestions.matches.length > 0)
                                page.add(suggestions.matches[suggestions.chosen])
                        } else if (enter) {
                            page.next(instrumentField)
                        } else if (event.key === Qt.Key_Down) {
                            suggestions.chosen = Math.min(suggestions.matches.length - 1, suggestions.chosen + 1)
                        } else if (event.key === Qt.Key_Up) {
                            suggestions.chosen = Math.max(0, suggestions.chosen - 1)
                        } else if (event.key === Qt.Key_Backspace && text === "") {
                            page.chosen = page.chosen.slice(0, -1)
                        } else {
                            event.accepted = false
                        }
                    }
                }
                Flow {
                    id: suggestions
                    property int chosen: 0
                    readonly property var matches: page.app.instrumentChoices(instrumentField.text)
                    Layout.fillWidth: true
                    visible: instrumentField.activeFocus
                    spacing: 6
                    Repeater {
                        model: suggestions.matches
                        Rectangle {
                            required property var modelData
                            required property int index
                            readonly property bool current: index === suggestions.chosen && instrumentField.text !== ""
                            width: match.implicitWidth + 16
                            height: 26
                            radius: 4
                            color: current ? Style.chosen : "white"
                            border.color: current ? Style.accent : Style.edge
                            border.width: current ? 2 : 1
                            Text {
                                id: match
                                anchors.centerIn: parent
                                text: parent.modelData.name
                                color: Style.ink
                                font.pixelSize: 13
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: page.add(parent.modelData)
                            }
                        }
                    }
                    Text {
                        visible: suggestions.matches.length === 0
                        text: qsTr("No instrument matches.")
                        color: Style.error
                        font.pixelSize: 13
                    }
                }
            }

            Caption { text: qsTr("Key") }
            Field { id: keyField; label: qsTr("Key, such as D, Bb or F#m") }
            Caption { text: qsTr("Time") }
            Field { id: timeField; label: qsTr("Time signature") }
            Caption { text: qsTr("Quarter notes per minute") }
            Field { id: tempoField; label: qsTr("Quarter notes per minute") }
            Caption { text: qsTr("Bars") }
            Field { id: barsField; label: qsTr("Number of bars") }
        }
        Text {
            Layout.fillWidth: true
            visible: text !== ""
            text: page.problem.message ?? ""
            color: Style.error
            wrapMode: Text.WordWrap
            font.pixelSize: 14
        }
        Row {
            spacing: 6
            KeyCap { text: "Enter" }
            Text { text: qsTr("Next"); color: Style.quiet; font.pixelSize: 12 }
            KeyCap { text: "Ctrl+Enter"; clickable: true; onClicked: page.create() }
            Text { text: qsTr("Create now"); color: Style.quiet; font.pixelSize: 12 }
            KeyCap { text: "Esc"; clickable: true; onClicked: page.app.cancelNewScore() }
            Text { text: qsTr("Back"); color: Style.quiet; font.pixelSize: 12 }
        }
    }
}
