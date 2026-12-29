import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import Toccata

Window {
    id: root

    required property Controller app

    readonly property color ink: "#1f2328"
    readonly property color quiet: "#59636e"
    readonly property color edge: "#d1d9e0"
    readonly property color modeColor: app.writing ? "#c44d00" : "#005ab5"

    width: 1200
    height: 800
    minimumWidth: 640
    minimumHeight: 420
    visible: true
    title: "Toccata"
    color: "white"

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ScoreView {
            id: score
            controller: root.app
            focus: true
            Layout.fillWidth: true
            Layout.fillHeight: true

            Accessible.role: Accessible.EditableText
            Accessible.name: qsTr("Score")
            Accessible.description: root.app.positionText

            Rectangle {
                visible: root.app.playing
                x: score.playMarker.x
                y: score.playMarker.y
                width: score.playMarker.width
                height: score.playMarker.height
                color: "#117733"
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: root.edge
        }

        // Status: mode, what the next note will be, where you are, what just happened.
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 10
            Layout.bottomMargin: 4
            spacing: 14

            Rectangle {
                implicitWidth: modeText.implicitWidth + 20
                implicitHeight: modeText.implicitHeight + 8
                radius: 4
                color: root.modeColor
                Text {
                    id: modeText
                    anchors.centerIn: parent
                    text: root.app.writing ? qsTr("WRITE") : qsTr("EDIT")
                    color: "white"
                    font.bold: true
                    font.pixelSize: 13
                }
            }
            Text {
                visible: root.app.writing
                text: root.app.inputText
                color: root.ink
                font.pixelSize: 14
                font.bold: true
            }
            Text {
                text: root.app.positionText
                color: root.quiet
                font.pixelSize: 14
            }
            Text {
                visible: root.app.playing
                text: qsTr("Playing")
                color: "#117733"
                font.pixelSize: 14
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                elide: Text.ElideLeft
                text: root.app.pendingText !== "" ? root.app.pendingText + " …" : root.app.message
                color: root.app.pendingText === "" && root.app.messageIsError ? "#b3261e" : root.ink
                font.pixelSize: 14
                font.bold: root.app.pendingText !== ""
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
        }

        // Hints: the keys that make sense now.
        Flow {
            Layout.fillWidth: true
            Layout.margins: 10
            Layout.topMargin: 4
            spacing: 14

            Repeater {
                model: root.app.hints
                Row {
                    required property var modelData
                    spacing: 5
                    Rectangle {
                        width: keyText.implicitWidth + 10
                        height: keyText.implicitHeight + 4
                        radius: 3
                        color: "#f0f2f4"
                        border.color: root.edge
                        Text {
                            id: keyText
                            anchors.centerIn: parent
                            text: parent.parent.modelData.keys
                            color: root.ink
                            font.pixelSize: 12
                        }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: parent.modelData.label
                        color: root.quiet
                        font.pixelSize: 12
                    }
                }
            }
        }
    }

    // One small question box for Go to, Send and Transpose.
    Rectangle {
        id: box

        property var choices: []
        property int chosen: 0

        function refreshChoices() {
            choices = root.app.askingForStaff ? root.app.staffChoices(field.text) : []
            chosen = 0
        }

        visible: root.app.asking
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.25
        width: 380
        height: content.implicitHeight + 32
        radius: 8
        color: "white"
        border.color: root.modeColor
        border.width: 2

        onVisibleChanged: {
            if (visible) {
                field.clear()
                refreshChoices()
                field.forceActiveFocus()
            } else {
                score.forceActiveFocus()
            }
        }

        ColumnLayout {
            id: content
            anchors.fill: parent
            anchors.margins: 16
            spacing: 8

            Text {
                text: root.app.question
                color: root.ink
                font.pixelSize: 14
                font.bold: true
            }
            TextField {
                id: field
                objectName: "answer"
                Layout.fillWidth: true
                font.pixelSize: 16
                color: root.ink
                Accessible.name: root.app.question
                onTextEdited: box.refreshChoices()
                onAccepted: {
                    if (box.choices.length > 0)
                        root.app.answerStaff(box.choices[box.chosen].staff)
                    else
                        root.app.answer(text)
                }
                Keys.onEscapePressed: root.app.cancelQuestion()
                Keys.onUpPressed: box.chosen = Math.max(0, box.chosen - 1)
                Keys.onDownPressed: box.chosen = Math.min(box.choices.length - 1, box.chosen + 1)
            }
            Repeater {
                model: box.choices
                Rectangle {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    implicitHeight: 30
                    radius: 4
                    color: index === box.chosen ? "#dbe9f8" : "transparent"
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        x: 8
                        text: (parent.index === box.chosen ? "› " : "   ") + parent.modelData.name
                        color: root.ink
                        font.pixelSize: 14
                    }
                }
            }
            Text {
                visible: root.app.messageIsError
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: root.app.message
                color: "#b3261e"
                font.pixelSize: 13
            }
        }
    }
}
