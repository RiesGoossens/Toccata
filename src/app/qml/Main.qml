import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import Toccata

Window {
    id: root

    required property Controller app
    required property WindowFrame frame

    readonly property color modeColor: app.writing ? Theme.write : Theme.edit
    readonly property color modeLine: app.writing ? Theme.writeLine : Theme.editLine

    Binding { target: Theme; property: "highContrast"; value: root.app.view.highContrast }
    Binding { target: Theme; property: "dark"; value: root.app.view.dark }
    Binding { target: Theme; property: "darkPaper"; value: root.app.view.darkPaper }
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
        toolTipBase: Theme.paper
        toolTipText: Theme.ink
    }

    width: 1200
    height: 800
    minimumWidth: 640
    minimumHeight: 420
    visible: false // until its frame is ready
    title: app.windowTitle
    color: Theme.paper

    // The pop-up window that waits for the user. The last one opened comes first.
    readonly property DialogWindow front: choiceWindow.wanted ? choiceWindow : captureWindow.wanted ? captureWindow : overlayWindow ? overlayWindow
                                        : questionWindow.wanted ? questionWindow : null
    readonly property DialogWindow overlayWindow: [null, paletteWindow, keysWindow, sheetWindow, printWindow, preferencesWindow][app.overlay]
    onFrontChanged: {
        app.front = front
        if (front)
            front.open()
        focusFront()
        const target = front ?? root
        target.requestActivate()
    }
    // Clicking this window or its button in the taskbar brings the pop-up forward.
    onActiveChanged: if (active && front) front.requestActivate()

    // Gives the keyboard to whatever is in front.
    function focusFront() {
        if (front)
            front.begun()
        else if (app.page === Controller.StartPage)
            startPage.forceActiveFocus()
        else if (app.page === Controller.NewScorePage)
            newScorePage.begin()
        else
            score.forceActiveFocus()
    }

    function focusUnlessMenu() {
        if (titleBar.isOpen())
            return // moved on to the next menu
        app.menuOpen = false
        focusFront()
    }

    readonly property int page: app.page
    onPageChanged: focusFront()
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
                const target = root.front ?? root
                target.requestActivate()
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
                const target = root.front ?? root
                target.requestActivate()
                Qt.callLater(root.focusFront)
            }
        }
    }

    // Whether the score itself is in front, so that the menu bar's letters work.
    readonly property bool scoreInFront: app.page === Controller.ScorePage && !front

    Connections {
        target: root.app
        function onMenuWanted() {
            if (root.scoreInFront)
                titleBar.openFirst()
        }
        function onKeypadCornerWanted() { keypad.nextCorner() }
    }

    Keypad {
        id: keypad
        objectName: "keypad"
        app: root.app
        main: root
        wanted: root.app.view.keypad && root.app.page === Controller.ScorePage && root.app.overlay === Controller.NoOverlay
    }

    TitleBar {
        id: titleBar
        anchors { left: parent.left; right: parent.right; top: parent.top }
        z: 1
        app: root.app
        frame: root.frame
        title: root.title
        active: root.active || !!root.front
        showMenu: root.app.page === Controller.ScorePage
        menuEnabled: root.scoreInFront
        onMenuClosed: root.focusUnlessMenu()
    }

    ColumnLayout {
        anchors { fill: parent; topMargin: titleBar.height }
        visible: root.app.page === Controller.ScorePage
        spacing: 0

        // Files and playback.
        Rectangle {
            Layout.fillWidth: true
            // A low window keeps its room for the score; everything here is in the menus too.
            visible: root.height >= Theme.px(360)
            implicitHeight: files.implicitHeight + Theme.px(10)
            color: Theme.toolbar

            BarEdge {}
            RowLayout {
                id: files
                anchors.verticalCenter: parent.verticalCenter
                x: Theme.px(8)
                width: parent.width - Theme.px(16)
                Flow {
                    Layout.fillWidth: true
                    BarButton { app: root.app; icon: "new"; entry: root.app.bar.file_new }
                    BarButton { app: root.app; icon: "open"; entry: root.app.bar.file_open }
                    BarButton { app: root.app; icon: "save"; entry: root.app.bar.file_save }
                    BarLine {}
                    BarButton { app: root.app; icon: "undo"; entry: root.app.bar.edit_undo }
                    BarButton { app: root.app; icon: "redo"; entry: root.app.bar.edit_redo }
                    BarLine {}
                    BarButton { app: root.app; icon: "rewind"; entry: root.app.bar.play_rewind }
                    BarButton { app: root.app; icon: root.app.playing ? "stop" : "play"; entry: root.app.bar.play_toggle }
                    BarButton { app: root.app; symbol: 0xE1D5; text: "= " + root.app.bar.tempo; entry: root.app.bar.tempo_set }
                    BarLine {}
                    BarButton {
                        app: root.app
                        text: root.app.bar.zoom + " ▾"
                        entry: ({ title: qsTr("Zoom") })
                        onClicked: zoomMenu.popup(this, 0, height)
                        AppMenu {
                            id: zoomMenu
                            app: root.app
                            items: root.app.zoomMenu
                            onClosed: root.focusUnlessMenu()
                        }
                    }
                }
                BarButton {
                    objectName: "searchButton"
                    visible: root.width >= Theme.px(760)
                    Layout.alignment: Qt.AlignTop
                    app: root.app
                    framed: true
                    showKeys: true
                    text: qsTr("Search all commands")
                    entry: root.app.bar.app_palette
                }
            }
        }

        // Notes.
        Rectangle {
            Layout.fillWidth: true
            visible: root.height >= Theme.px(430)
            implicitHeight: notes.implicitHeight + Theme.px(10)
            color: Theme.toolbar

            BarEdge {}
            Flow {
                id: notes
                anchors.verticalCenter: parent.verticalCenter
                x: Theme.px(8)
                width: parent.width - Theme.px(16)
                BarButton { app: root.app; framed: true; showKeys: !root.app.writing; text: qsTr("Write"); entry: root.app.bar.write }
                Repeater {
                    model: root.app.noteBar.length
                    Row {
                        id: place
                        required property int index
                        readonly property var note: root.app.noteBar[index]
                        BarLine { visible: place.note.line }
                        BarButton {
                            app: root.app
                            symbol: place.note.symbol
                            icon: symbol === 0 && text === "" ? "tie" : ""
                            text: place.note.text
                            entry: place.note
                        }
                    }
                }
                BarLine {}
                BarButton { app: root.app; framed: true; showKeys: true; text: qsTr("Keypad"); on: root.app.view.keypad; entry: root.app.bar.app_keypad }
            }
        }

        ScoreTabs {
            Layout.fillWidth: true
            visible: root.height >= Theme.px(430)
            app: root.app
        }

        ScoreView {
            id: score
            controller: root.app
            desk: Theme.desk
            edge: Theme.edge
            paper: Theme.scorePaper
            ink: Theme.music
            editColor: Theme.scoreEdit
            writeColor: Theme.scoreWrite
            voice2Color: Theme.voice2
            voice3Color: Theme.voice3
            voice4Color: Theme.voice4
            warningColor: Theme.outOfRange
            focus: true
            clip: true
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
                color: Theme.scorePlay
            }
            ScrollBar {
                id: upDown
                anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
                policy: size < 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                focusPolicy: Qt.NoFocus
                Accessible.ignored: true
                size: Math.min(1, score.height / score.content.height)
                onPositionChanged: if (pressed) score.scrollTo(Qt.point(score.scroll.x, position * score.content.height))
                Binding on position { when: !upDown.pressed; value: score.scroll.y / score.content.height }
            }
            ScrollBar {
                id: leftRight
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; rightMargin: upDown.visible ? upDown.width : 0 }
                orientation: Qt.Horizontal
                policy: size < 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                focusPolicy: Qt.NoFocus
                Accessible.ignored: true
                size: Math.min(1, score.width / score.content.width)
                onPositionChanged: if (pressed) score.scrollTo(Qt.point(position * score.content.width, score.scroll.y))
                Binding on position { when: !leftRight.pressed; value: score.scroll.x / score.content.width }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 3
            color: root.modeLine
        }

        // Status: mode, what the next note will be, where you are, what just happened.
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: status.implicitHeight
            color: Theme.toolbar
            ColumnLayout {
                id: status
                width: parent.width
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 10
                    Layout.bottomMargin: 4
                    spacing: Theme.px(14)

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
                Flickable {
                    objectName: "hints"
                    Layout.fillWidth: true
                    Layout.margins: 10
                    Layout.topMargin: 4
                    // A low window keeps its room for the score. The wheel shows the rest, and so does F1.
                    readonly property real rowHeight: (hintFlow.children[0]?.height ?? Theme.px(20)) + hintFlow.spacing
                    readonly property int rowsThatFit: Math.max(1, Math.floor((root.height * 0.25 + hintFlow.spacing) / rowHeight))
                    implicitHeight: Math.min(hintFlow.implicitHeight, rowsThatFit * rowHeight - hintFlow.spacing)
                    ScrollBar.vertical: ScrollBar { policy: parent.contentHeight > parent.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff; focusPolicy: Qt.NoFocus }
                    contentHeight: hintFlow.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true
                    Flow {
                        id: hintFlow
                        width: parent.width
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
                                            question.accept()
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
            }
        }
    }

    StartPage {
        id: startPage
        anchors { fill: parent; topMargin: titleBar.height }
        app: root.app
        visible: root.app.page === Controller.StartPage
    }
    NewScorePage {
        id: newScorePage
        anchors { fill: parent; topMargin: titleBar.height }
        app: root.app
        visible: root.app.page === Controller.NewScorePage
    }

    // While a pop-up window is open, this one only brings it forward. A search is closed instead.
    MouseArea {
        anchors.fill: parent
        z: 2
        visible: !!root.front
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: {}
        onPressed: {
            if (root.front === paletteWindow) {
                root.app.closeOverlay()
            } else {
                root.front.raise()
                root.front.requestActivate()
            }
        }
    }

    DialogWindow {
        id: questionWindow
        app: root.app
        owner: root
        wanted: root.app.asking
        title: "Toccata"
        roomWidth: question.implicitWidth
        roomHeight: question.implicitHeight
        onBegun: question.begin()
        onDismissed: root.app.cancelQuestion()
        QuestionBox { id: question; anchors.fill: parent; focus: true; app: root.app }
    }
    DialogWindow {
        id: paletteWindow
        app: root.app
        owner: root
        wanted: root.app.overlay === Controller.PaletteOverlay
        title: qsTr("All commands")
        roomWidth: Theme.px(620)
        roomHeight: Theme.px(520)
        onBegun: commandPalette.begin()
        onDismissed: root.app.closeOverlay()
        CommandPalette { id: commandPalette; anchors.fill: parent; focus: true; app: root.app }
    }
    DialogWindow {
        id: keysWindow
        app: root.app
        owner: root
        wanted: root.app.overlay === Controller.KeysOverlay
        title: qsTr("Change keys")
        resizable: true
        roomWidth: Theme.px(900)
        roomHeight: Theme.px(680)
        onBegun: keysPage.begin()
        onDismissed: root.app.closeOverlay()
        KeysPage { id: keysPage; anchors.fill: parent; focus: true; app: root.app }
    }
    DialogWindow {
        id: sheetWindow
        app: root.app
        owner: root
        wanted: root.app.overlay === Controller.CheatSheetOverlay
        title: qsTr("All keys")
        resizable: true
        roomWidth: Theme.px(1120)
        roomHeight: Theme.px(720)
        onBegun: cheatSheet.begin()
        onDismissed: root.app.closeOverlay()
        CheatSheet { id: cheatSheet; anchors.fill: parent; focus: true; app: root.app }
    }
    DialogWindow {
        id: printWindow
        app: root.app
        owner: root
        wanted: root.app.overlay === Controller.PrintOverlay
        title: qsTr("Print and PDF")
        resizable: true
        roomWidth: Theme.px(960)
        roomHeight: Theme.px(680)
        onBegun: printPage.begin()
        onDismissed: root.app.closeOverlay()
        PrintPage { id: printPage; anchors.fill: parent; focus: true; app: root.app; visible: printWindow.wanted }
    }
    DialogWindow {
        id: preferencesWindow
        app: root.app
        owner: root
        wanted: root.app.overlay === Controller.PreferencesOverlay
        title: qsTr("Preferences")
        resizable: true
        roomWidth: Theme.px(720)
        roomHeight: Theme.px(640)
        onBegun: preferences.begin()
        onDismissed: root.app.closeOverlay()
        PreferencesPage { id: preferences; anchors.fill: parent; focus: true; app: root.app }
    }
    DialogWindow {
        id: captureWindow
        app: root.app
        owner: keysWindow
        wanted: root.app.keys.capturing
        title: qsTr("New key")
        roomWidth: capture.implicitWidth
        roomHeight: capture.implicitHeight
        onBegun: capture.begin()
        onDismissed: root.app.keys.cancelCapture()
        CaptureBox { id: capture; anchors.fill: parent; focus: true; app: root.app }
    }
    DialogWindow {
        id: choiceWindow
        app: root.app
        owner: root.overlayWindow ?? root
        wanted: choiceBox.buttons.length > 0
        title: "Toccata"
        roomWidth: choiceBox.implicitWidth
        roomHeight: choiceBox.implicitHeight
        onBegun: choiceBox.begin()
        // The last button is the one that changes nothing.
        onDismissed: root.app.choose(choiceBox.buttons.length - 1)
        ChoiceBox { id: choiceBox; objectName: "choice"; anchors.fill: parent; focus: true; app: root.app }
    }
}
