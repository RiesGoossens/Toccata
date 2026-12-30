import QtQuick
import QtQuick.Controls.Basic
import Toccata

// A question with buttons. Each button has a key; Enter takes the first one.
FocusScope {
    id: box

    required property var app
    readonly property var buttons: app.choice.buttons ?? []

    function begin() { forceActiveFocus() }

    implicitWidth: Math.max(Theme.px(460), strip.implicitWidth)
    implicitHeight: question.implicitHeight + Theme.px(48) + strip.implicitHeight

    Accessible.role: Accessible.Dialog
    Accessible.name: app.choice.text ?? ""

    // One question can follow another in the same window.
    readonly property string words: app.choice.text ?? ""
    onWordsChanged: if (words !== "" && activeFocus) Accessible.announce(words, Accessible.Assertive)

    Keys.onPressed: event => {
        event.accepted = true
        for (let i = 0; i < buttons.length; ++i) {
            const key = buttons[i].key
            if (key === "Esc" ? event.key === Qt.Key_Escape : event.key === key.charCodeAt(0)) {
                app.choose(i)
                return
            }
        }
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
            app.choose(0)
        else if (event.key === Qt.Key_Up || event.key === Qt.Key_Down)
            scroller.flick(0, event.key === Qt.Key_Up ? 600 : -600)
    }

    Rectangle { anchors.fill: parent; anchors.bottomMargin: strip.height; color: Theme.card }
    Flickable { // scrolls only on a small screen
        id: scroller
        anchors { fill: parent; bottomMargin: strip.height }
        contentHeight: question.implicitHeight + Theme.px(48)
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.vertical: ScrollBar { focusPolicy: Qt.NoFocus }
        Text {
            id: question
            x: Theme.px(24)
            y: Theme.px(24)
            width: scroller.width - 2 * x
            text: box.app.choice.text ?? ""
            color: Theme.ink
            font.pixelSize: Theme.px(14)
            lineHeight: 1.15
            wrapMode: Text.WordWrap
            Accessible.ignored: true
        }
    }
    DialogButtons {
        id: strip
        anchors.bottom: parent.bottom
        width: parent.width
        buttons: box.buttons
        onChosen: index => box.app.choose(index)
    }
}
