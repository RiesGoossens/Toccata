import QtQuick
import Toccata

// The text that is typed in the score itself, at the place and in the size that it will have.
Rectangle {
    id: box

    required property var app
    required property var score

    // Shows the word that is typed now, ready to be replaced. With `back` it goes on at the end of it.
    function begin(back) {
        field.show(app.typedWord())
        if (!back)
            field.selectAll()
        field.forceActiveFocus()
    }

    readonly property real room: Theme.px(3)
    readonly property real textWidth: Math.max(field.implicitWidth, score.typingSize)
    readonly property real textLeft: score.typingAt.x - textWidth * score.typingAlign / 2
    readonly property real leftEdge: Math.min(textLeft, score.typingArea.x) - room
    readonly property real topEdge: Math.min(score.typingAt.y - field.baselineOffset, score.typingArea.y)

    visible: app.typing
    x: leftEdge
    y: topEdge
    width: Math.max(textLeft + textWidth, score.typingArea.x + score.typingArea.width) + room - leftEdge
    height: Math.max(score.typingAt.y - field.baselineOffset + field.implicitHeight, score.typingArea.y + score.typingArea.height) - topEdge
    color: Theme.scorePaper
    radius: Theme.px(2)
    border { width: 1; color: Theme.scoreEdit }

    Connections {
        target: box.app
        function onWordChanged(back) { if (box.app.typing) box.begin(back) }
    }

    TextInput {
        id: field
        objectName: "scoreText"

        property bool showing: false
        function show(word) {
            showing = true
            text = word
            showing = false
        }

        x: box.textLeft - box.leftEdge
        y: box.score.typingAt.y - baselineOffset - box.topEdge
        width: box.textWidth
        horizontalAlignment: [TextInput.AlignLeft, TextInput.AlignHCenter, TextInput.AlignRight][box.score.typingAlign]
        color: Theme.music
        selectionColor: Theme.accent
        selectedTextColor: Theme.paper
        selectByMouse: true
        font { family: "Edwin"; pixelSize: Math.max(1, box.score.typingSize); bold: box.score.typingBold }
        onTextChanged: if (!showing) box.app.typeText(text)
        onActiveFocusChanged: if (!activeFocus) deselect()

        Accessible.role: Accessible.EditableText
        Accessible.name: box.app.question

        Keys.onPressed: event => {
            const all = length > 0 && selectedText === text
            const atStart = cursorPosition === 0 || all
            const atEnd = cursorPosition === length || all
            const shift = event.modifiers & Qt.ShiftModifier
            switch (event.key) {
            case Qt.Key_Return:
            case Qt.Key_Enter: box.app.finishTyping(); break
            case Qt.Key_Escape: box.app.cancelQuestion(); break
            case Qt.Key_Up: box.app.typeVerse(-1); break
            case Qt.Key_Down: box.app.typeVerse(1); break
            case Qt.Key_Tab: box.app.moveTyping(1); break
            case Qt.Key_Backtab: box.app.moveTyping(-1); break
            // A word that is shown but not changed stays.
            case Qt.Key_Space: if (!all || !box.app.moveTyping(1)) return; break
            case Qt.Key_Backspace: if (length > 0 && (all || !atStart) || !box.app.moveTyping(-1)) return; break
            case Qt.Key_Left: if (shift || !atStart || !box.app.moveTyping(-1)) return; break
            case Qt.Key_Right: if (shift || !atEnd || !box.app.moveTyping(1)) return; break
            default: return
            }
            event.accepted = true
        }
    }
}
