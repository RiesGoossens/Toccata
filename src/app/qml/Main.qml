import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import Toccata
import "Style.js" as Style

Window {
    id: root

    required property Controller app

    readonly property color ink: Style.ink
    readonly property color quiet: Style.quiet
    readonly property color edge: Style.edge
    readonly property color modeColor: app.writing ? "#c44d00" : "#005ab5"

    width: 1200
    height: 800
    minimumWidth: 640
    minimumHeight: 420
    visible: true
    title: app.windowTitle
    color: "white"

    // Gives the keyboard to whatever is in front.
    function focusFront() {
        if (choiceBox.visible)
            choiceBox.forceActiveFocus()
        else if (app.page === Controller.StartPage)
            startPage.forceActiveFocus()
        else if (app.page === Controller.NewScorePage)
            newScorePage.begin()
        else if (box.visible)
            field.forceActiveFocus()
        else
            score.forceActiveFocus()
    }

    readonly property int page: app.page
    onPageChanged: focusFront()
    Component.onCompleted: focusFront()

    onClosing: close => close.accepted = app.readyToClose()

    Connections {
        target: root.app
        function onCloseNow() { root.close() }
        function onFileWanted(saving, suggestion) {
            fileDialog.fileMode = saving ? FileDialog.SaveFile : FileDialog.OpenFile
            fileDialog.currentFolder = saving ? "" : suggestion
            if (saving)
                fileDialog.selectedFile = suggestion
            fileDialog.open()
        }
    }

    FileDialog {
        id: fileDialog
        objectName: "fileDialog"
        nameFilters: [qsTr("Toccata scores (*.toccata)"), qsTr("All files (*)")]
        defaultSuffix: "toccata"
        onAccepted: root.app.fileChosen(selectedFile)
        onRejected: root.app.fileCancelled()
        onVisibleChanged: {
            if (!visible) {
                root.requestActivate()
                Qt.callLater(root.focusFront)
            }
        }
    }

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

            Button {
                text: qsTr("File")
                focusPolicy: Qt.NoFocus
                font.pixelSize: 13
                implicitWidth: 52
                implicitHeight: 26
                padding: 0
                onClicked: fileMenu.popup(0, -fileMenu.height)

                Menu {
                    id: fileMenu
                    onClosed: root.focusFront()
                    MenuItem { text: qsTr("New score\tCtrl+N"); onTriggered: root.app.runCommand("file.new") }
                    MenuItem { text: qsTr("Open\tCtrl+O"); onTriggered: root.app.runCommand("file.open") }
                    MenuItem { text: qsTr("Save\tCtrl+S"); onTriggered: root.app.runCommand("file.save") }
                    MenuItem { text: qsTr("Save as\tCtrl+Shift+S"); onTriggered: root.app.runCommand("file.saveAs") }
                }
            }

            Rectangle {
                implicitWidth: modeText.implicitWidth + 20
                implicitHeight: modeText.implicitHeight + 8
                radius: 4
                color: root.modeColor
                Text {
                    id: modeText
                    anchors.centerIn: parent
                    text: root.app.writing ? qsTr("WRITE") : root.app.selecting ? qsTr("SELECT") : qsTr("EDIT")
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
                    id: hint
                    required property var modelData
                    spacing: 5
                    Repeater {
                        model: hint.modelData.keys
                        KeyCap {
                            required property string modelData
                            text: modelData
                            clickable: modelData !== "1-9"
                            onClicked: {
                                if (!root.app.asking)
                                    root.app.pressKey(modelData)
                                else if (modelData === "Esc")
                                    root.app.cancelQuestion()
                                else
                                    field.accepted()
                            }
                        }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: hint.modelData.label
                        color: root.quiet
                        font.pixelSize: 12
                    }
                }
            }
        }
    }

    // One small question box for commands that need an answer.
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
                root.focusFront()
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

    StartPage {
        id: startPage
        anchors.fill: parent
        app: root.app
        visible: root.app.page === Controller.StartPage
    }
    NewScorePage {
        id: newScorePage
        anchors.fill: parent
        app: root.app
        visible: root.app.page === Controller.NewScorePage
    }
    ChoiceBox {
        id: choiceBox
        objectName: "choice"
        app: root.app
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.25
        onVisibleChanged: root.focusFront()
    }
}
