import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import Toccata

Window {
    id: root

    required property Controller app

    readonly property color modeColor: app.writing ? Theme.write : Theme.edit

    Binding { target: Theme; property: "highContrast"; value: root.app.view.highContrast }
    Binding { target: Theme; property: "size"; value: root.app.view.size }

    // For the text fields, buttons and menus that Qt draws.
    palette {
        window: Theme.paper
        windowText: Theme.ink
        base: Theme.paper
        text: Theme.ink
        button: Theme.cap
        buttonText: Theme.ink
        light: Theme.chosen
        midlight: Theme.chosen
        mid: Theme.edge
        dark: Theme.ink
        highlight: Theme.accent
        highlightedText: Theme.paper
        placeholderText: Theme.quiet
    }

    width: 1200
    height: 800
    minimumWidth: 640
    minimumHeight: 420
    visible: true
    title: app.windowTitle
    color: Theme.paper

    // Gives the keyboard to whatever is in front.
    function focusFront() {
        if (choiceBox.visible)
            choiceBox.forceActiveFocus()
        else if (app.overlay === Controller.PaletteOverlay)
            commandPalette.begin()
        else if (app.overlay === Controller.KeysOverlay)
            keysPage.begin()
        else if (app.overlay === Controller.CheatSheetOverlay)
            cheatSheet.begin()
        else if (app.overlay === Controller.PrintOverlay)
            printPage.begin()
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
    readonly property int overlay: app.overlay
    onOverlayChanged: focusFront()
    Component.onCompleted: focusFront()

    onClosing: close => close.accepted = app.readyToClose()

    Connections {
        target: root.app
        function onCloseNow() { root.close() }
        function onAnnounce(text) { score.Accessible.announce(text, Accessible.Assertive) }
        function onFolderWanted(suggestion) {
            folderDialog.currentFolder = suggestion
            folderDialog.open()
        }
        function onFileWanted(saving, suggestion, filter, suffix) {
            fileDialog.nameFilters = [filter, qsTr("All files (*)")]
            fileDialog.defaultSuffix = suffix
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
        onAccepted: root.app.fileChosen(selectedFile)
        onRejected: root.app.fileCancelled()
        onVisibleChanged: {
            if (!visible) {
                root.requestActivate()
                Qt.callLater(root.focusFront)
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Folder for the parts")
        onAccepted: root.app.fileChosen(selectedFolder)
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
        spacing: Theme.px(0)

        RowLayout {
            spacing: 0
            ScoreView {
                id: score
                controller: root.app
                paper: Theme.paper
                ink: Theme.music
                editColor: Theme.edit
                writeColor: Theme.write
                voice2Color: Theme.voice2
                voice3Color: Theme.voice3
                voice4Color: Theme.voice4
                warningColor: Theme.outOfRange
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
                    color: Theme.play
                }
            }
            Keypad {
                visible: root.app.view.keypad
                app: root.app
                Layout.fillHeight: true
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.edge
        }

        // Status: mode, what the next note will be, where you are, what just happened.
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 10
            Layout.bottomMargin: 4
            spacing: Theme.px(14)

            Button {
                text: qsTr("Menu")
                focusPolicy: Qt.NoFocus
                font.pixelSize: Theme.px(13)
                implicitWidth: Theme.px(58)
                implicitHeight: Theme.px(26)
                padding: 0
                onClicked: menu.popup(0, -menu.height)

                Menu {
                    id: menu
                    implicitWidth: Theme.px(300)
                    onClosed: root.focusFront()
                    Repeater {
                        model: root.app.menu
                        MenuItem {
                            required property var modelData
                            implicitHeight: Theme.px(30)
                            font.pixelSize: Theme.px(13)
                            text: modelData.title + "\t" + modelData.keys
                            onTriggered: root.app.runAction(modelData.action)
                        }
                    }
                }
            }

            Rectangle {
                implicitWidth: modeText.implicitWidth + Theme.px(20)
                implicitHeight: modeText.implicitHeight + 8
                radius: 4
                color: root.modeColor
                Text {
                    id: modeText
                    anchors.centerIn: parent
                    text: root.app.writing ? qsTr("WRITE") : root.app.selectedVoice > 0 ? qsTr("SELECT VOICE %1").arg(root.app.selectedVoice) : root.app.selecting ? qsTr("SELECT") : qsTr("EDIT")
                    color: Theme.onBadge
                    font.bold: true
                    font.pixelSize: Theme.px(13)
                }
            }
            Text {
                visible: root.app.writing
                text: root.app.inputText
                color: Theme.ink
                font.pixelSize: Theme.px(14)
                font.bold: true
            }
            Text {
                text: root.app.positionText
                color: Theme.quiet
                font.pixelSize: Theme.px(14)
            }
            Text {
                visible: root.app.playing
                text: qsTr("Playing")
                color: Theme.play
                font.pixelSize: Theme.px(14)
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                elide: Text.ElideLeft
                text: root.app.pendingText !== "" ? root.app.pendingText + " …" : root.app.message
                color: root.app.pendingText === "" && root.app.messageIsError ? Theme.error : Theme.ink
                font.pixelSize: Theme.px(14)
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
            spacing: Theme.px(14)

            Repeater {
                model: root.app.hints
                Row {
                    id: hint
                    required property var modelData
                    spacing: Theme.px(5)
                    Repeater {
                        model: hint.modelData.keys
                        KeyCap {
                            required property var modelData
                            text: modelData.text
                            clickable: modelData.key !== "1-9"
                            onClicked: {
                                if (!root.app.asking)
                                    root.app.pressKey(modelData.key)
                                else if (modelData.key === "Esc")
                                    root.app.cancelQuestion()
                                else
                                    field.accepted()
                            }
                        }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: hint.modelData.label
                        color: Theme.quiet
                        font.pixelSize: Theme.px(12)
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
            choices = root.app.askingForChoice ? root.app.choices(field.text) : []
            chosen = 0
        }

        visible: root.app.asking
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.25
        width: Math.min(Theme.px(380), parent.width - 40)
        height: content.implicitHeight + 32
        radius: 8
        color: Theme.paper
        border.color: root.modeColor
        border.width: 2

        onVisibleChanged: {
            if (visible) {
                field.text = root.app.startText
                field.selectAll()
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
            spacing: Theme.px(8)

            Text {
                text: root.app.question
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.ink
                font.pixelSize: Theme.px(14)
                font.bold: true
            }
            TextField {
                id: field
                objectName: "answer"
                Layout.fillWidth: true
                font.pixelSize: Theme.px(16)
                color: Theme.ink
                Accessible.name: root.app.question
                onTextEdited: box.refreshChoices()
                onAccepted: {
                    if (box.choices.length > 0)
                        root.app.answerChoice(box.choices[box.chosen].value)
                    else
                        root.app.answer(text)
                }
                Keys.onEscapePressed: root.app.cancelQuestion()
                Keys.onUpPressed: box.chosen = Math.max(0, box.chosen - 1)
                Keys.onDownPressed: box.chosen = Math.min(box.choices.length - 1, box.chosen + 1)
            }
            ListView {
                id: choiceList
                objectName: "choices"
                visible: box.choices.length > 0
                Layout.fillWidth: true
                implicitHeight: Math.min(contentHeight, Theme.px(240))
                clip: true
                model: box.choices
                currentIndex: box.chosen
                onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    width: ListView.view.width
                    implicitHeight: Theme.px(30)
                    radius: 4
                    color: index === box.chosen ? Theme.chosen : "transparent"
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        x: 8
                        text: (parent.index === box.chosen ? "› " : "   ") + parent.modelData.name
                        color: Theme.ink
                        font.pixelSize: Theme.px(14)
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.app.answerChoice(parent.modelData.value)
                    }
                }
            }
            Text {
                visible: root.app.messageIsError
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: root.app.message
                color: Theme.error
                font.pixelSize: Theme.px(13)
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
    CommandPalette {
        id: commandPalette
        app: root.app
        visible: root.app.overlay === Controller.PaletteOverlay
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.min(80, parent.height * 0.1)
    }
    KeysPage {
        id: keysPage
        anchors.fill: parent
        app: root.app
        visible: root.app.overlay === Controller.KeysOverlay
    }
    CheatSheet {
        id: cheatSheet
        anchors.fill: parent
        app: root.app
        visible: root.app.overlay === Controller.CheatSheetOverlay
    }
    PrintPage {
        id: printPage
        anchors.fill: parent
        app: root.app
        visible: root.app.overlay === Controller.PrintOverlay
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
