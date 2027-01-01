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

    // A low window keeps its room for the score; everything in the toolbars is in the menus too.
    readonly property bool roomForFiles: height >= Theme.px(360)
    readonly property bool roomForNotes: height >= Theme.px(430)
    readonly property bool roomForAll: width >= Theme.px(1080)

    Binding { target: Theme; property: "highContrast"; value: root.app.view.highContrast }
    Binding { target: Theme; property: "dark"; value: root.app.view.dark }
    Binding { target: Theme; property: "darkPaper"; value: root.app.view.darkPaper }
    Binding { target: Theme; property: "size"; value: root.app.view.size }
    Binding { target: Theme; property: "buttonKeys"; value: root.app.view.buttonKeys && root.height >= Theme.px(560) }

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
    readonly property DialogWindow overlayWindow: [null, paletteWindow, keysWindow, sheetWindow, printWindow, preferencesWindow, newsWindow][app.overlay]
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
        else if (app.typing)
            scoreText.begin()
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
    readonly property bool typing: app.typing
    onTypingChanged: if (!titleBar.isOpen()) focusFront()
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

        // Files, editing and playback.
        ToolRow {
            Layout.fillWidth: true
            visible: root.roomForFiles

            BarButton { app: root.app; icon: "new"; entry: root.app.bar.file_new }
            BarButton { app: root.app; icon: "open"; entry: root.app.bar.file_open }
            BarButton { app: root.app; icon: "save"; entry: root.app.bar.file_save }
            BarLine {}
            BarButton { app: root.app; icon: "undo"; entry: root.app.bar.edit_undo }
            BarButton { app: root.app; icon: "redo"; entry: root.app.bar.edit_redo }
            BarLine { visible: root.roomForAll }
            BarButton { visible: root.roomForAll; app: root.app; icon: "select"; on: root.app.selecting; entry: root.app.bar.select_start }
            BarButton { visible: root.roomForAll; app: root.app; icon: "copy"; entry: root.app.bar.music_copy }
            BarButton { visible: root.roomForAll; app: root.app; icon: "paste"; entry: root.app.bar.music_paste }
            BarButton { visible: root.roomForAll; app: root.app; icon: "delete"; entry: root.app.bar.music_delete }
            BarLine { visible: root.roomForAll }
            BarButton { visible: root.roomForAll; app: root.app; icon: "repeat"; entry: root.app.bar.music_repeat }
            BarButton { visible: root.roomForAll; app: root.app; icon: "again"; entry: root.app.bar.edit_again }
            BarButton { visible: root.roomForAll; app: root.app; icon: "send"; entry: root.app.bar.music_send }
            BarButton { visible: root.roomForAll; app: root.app; icon: "transpose"; entry: root.app.bar.music_transpose }
            BarButton { visible: root.roomForAll; app: root.app; icon: "goto"; entry: root.app.bar.cursor_goto }
            BarLine {}
            BarButton { app: root.app; icon: "rewind"; entry: root.app.bar.play_rewind }
            BarButton { app: root.app; icon: root.app.playing ? "stop" : "play"; on: root.app.playing; entry: root.app.bar.play_toggle }
            BarButton { app: root.app; symbol: 0xE1D5; text: "= " + root.app.bar.tempo; entry: root.app.bar.tempo_set }
            BarLine {}
            BarButton {
                app: root.app
                text: root.app.bar.zoom
                opens: true
                entry: ({ title: qsTr("Zoom") })
                onClicked: zoomMenu.popup(this, 0, height)
                AppMenu {
                    id: zoomMenu
                    app: root.app
                    items: root.app.zoomMenu
                    onClosed: root.focusUnlessMenu()
                }
            }

            atRight: BarButton {
                objectName: "searchButton"
                visible: root.width >= Theme.px(760)
                app: root.app
                framed: true
                showKeys: true
                icon: "search"
                iconSize: 16
                text: root.width >= Theme.px(1180) ? qsTr("Search") : ""
                entry: root.app.bar.app_palette
            }
        }

        // The mode, and notes.
        ToolRow {
            Layout.fillWidth: true
            visible: root.roomForNotes
            lineColor: root.app.writing ? Theme.writeLine : Theme.edge
            lineWidth: root.app.writing ? 2 : 1

            ModeSwitch { app: root.app }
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
            Repeater {
                model: root.app.groupBar.length
                BarButton {
                    required property int index
                    app: root.app
                    entry: root.app.groupBar[index]
                    icon: entry.icon
                    symbol: entry.symbol
                    opens: root.width >= Theme.px(1300)
                    on: root.app.pendingText === entry.key
                    onClicked: on ? root.app.pressKey("Esc") : root.app.pressKey(entry.key)
                }
            }
            BarLine { visible: root.roomForAll }
            BarButton { visible: root.roomForAll; app: root.app; text: qsTr("Key"); entry: root.app.bar.key_set }
            BarButton { visible: root.roomForAll; app: root.app; text: qsTr("Time"); entry: root.app.bar.time_set }
            BarButton { visible: root.roomForAll; app: root.app; text: qsTr("Lyrics"); entry: root.app.bar.lyrics_set }

            atRight: Row {
                BarButton { app: root.app; icon: "keypad"; on: root.app.view.keypad; entry: root.app.bar.app_keypad }
                BarButton { app: root.app; icon: "help"; entry: root.app.bar.app_cheatSheet }
            }
        }

        ScoreTabs {
            Layout.fillWidth: true
            visible: root.roomForNotes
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

            ScoreTextField { id: scoreText; app: root.app; score: score }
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

        // What your keys did, and where you are.
        Rectangle {
            objectName: "status"
            Layout.fillWidth: true
            implicitHeight: Theme.px(34)
            color: Theme.toolbar
            Rectangle { width: parent.width; height: 1; color: Theme.edge }
            RowLayout {
                id: status
                x: Theme.px(14)
                width: parent.width - 2 * x
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.px(14)

                KeyCap {
                    visible: root.app.pendingText !== "" && !root.app.typing
                    text: root.app.pendingText
                }
                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: root.app.typing ? root.app.message || root.app.question : root.app.pendingText !== "" ? root.app.pendingTitle : root.app.message
                    color: (root.app.typing || root.app.pendingText === "") && root.app.messageIsError ? Theme.error : Theme.ink
                    font.pixelSize: Theme.px(13)
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
                Text {
                    visible: root.app.playing
                    text: qsTr("Playing")
                    color: Theme.play
                    font.pixelSize: Theme.px(13)
                    font.weight: Font.DemiBold
                }
                Text {
                    // The switch above shows the mode, if there is room for it.
                    readonly property string mode: root.app.selectedVoice > 0 ? qsTr("Selecting voice %1").arg(root.app.selectedVoice)
                                                 : root.app.selecting ? qsTr("Selecting") : root.roomForNotes ? "" : root.app.writing ? qsTr("Write") : qsTr("Edit")
                    visible: text !== ""
                    text: [mode, root.app.writing ? root.app.inputText : ""].filter(part => part).join(": ")
                    color: root.app.writing ? Theme.writeText : Theme.accent
                    font.pixelSize: Theme.px(13)
                    font.weight: Font.DemiBold
                }
                Text {
                    Layout.maximumWidth: root.width * 0.5
                    elide: Text.ElideRight
                    text: root.app.positionText
                    color: Theme.quiet
                    font.pixelSize: Theme.px(13)
                }
            }
        }
    }

    // The next keys, while a command waits for one.
    KeyGuide {
        id: guide
        app: root.app
        room: Qt.rect(0, score.mapToItem(null, 0, 0).y, root.width, score.height)
        away: score.mapToItem(null, score.cursorArea)
        wanted: root.app.page === Controller.ScorePage && root.app.pendingText !== "" && !root.app.asking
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
        wanted: root.app.asking && !root.app.typing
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
        id: newsWindow
        app: root.app
        owner: root
        wanted: root.app.overlay === Controller.NewsOverlay
        title: qsTr("What’s new")
        resizable: true
        roomWidth: Theme.px(680)
        roomHeight: Theme.px(640)
        onBegun: whatsNew.begin()
        onDismissed: root.app.closeOverlay()
        WhatsNew { id: whatsNew; anchors.fill: parent; focus: true; app: root.app }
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
