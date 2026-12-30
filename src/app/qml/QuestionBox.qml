import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Toccata

// One small question for commands that need an answer, such as the title or a key signature.
FocusScope {
    id: box

    required property var app
    property var choices: []
    property int chosen: 0

    function begin() {
        field.text = app.startText
        field.selectAll()
        refreshChoices()
        field.forceActiveFocus()
    }
    function refreshChoices() {
        choices = app.askingForChoice ? app.choices(field.text) : []
        chosen = 0
    }
    function accept() {
        if (choices.length > 0)
            app.answerChoice(choices[chosen].value)
        else
            app.answer(field.text)
    }

    implicitWidth: Theme.px(440)
    implicitHeight: content.implicitHeight + Theme.px(40) + strip.implicitHeight

    Accessible.role: Accessible.Dialog
    Accessible.name: app.question

    Rectangle { anchors.fill: parent; anchors.bottomMargin: strip.height; color: Theme.card }
    ColumnLayout {
        id: content
        x: Theme.px(20)
        y: Theme.px(20)
        width: parent.width - 2 * x
        spacing: Theme.px(10)

        Text {
            text: box.app.question
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.ink
            font.pixelSize: Theme.px(14)
        }
        SearchBox {
            id: field
            objectName: "answer"
            Layout.fillWidth: true
            Accessible.name: box.app.question
            onTextEdited: box.refreshChoices()
            onAccepted: box.accept()
            Keys.onEscapePressed: box.app.cancelQuestion()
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
            boundsBehavior: Flickable.StopAtBounds
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: ListView.view.width
                implicitHeight: Theme.px(32)
                radius: Theme.px(4)
                color: index === box.chosen ? Theme.chosen : "transparent"
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    x: Theme.px(8)
                    text: (parent.index === box.chosen ? "› " : "   ") + parent.modelData.name
                    color: Theme.ink
                    font.pixelSize: Theme.px(14)
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: box.app.answerChoice(parent.modelData.value)
                }
            }
        }
        Text {
            visible: box.app.messageIsError
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: box.app.message
            color: Theme.error
            font.pixelSize: Theme.px(13)
        }
    }
    DialogButtons {
        id: strip
        anchors.bottom: parent.bottom
        width: parent.width
        buttons: [{ label: qsTr("OK"), key: "Enter" }, { label: qsTr("Cancel"), key: "Esc" }]
        onChosen: index => index === 0 ? box.accept() : box.app.cancelQuestion()
    }
}
