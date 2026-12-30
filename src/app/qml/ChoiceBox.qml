import QtQuick
import QtQuick.Layouts
import Toccata

// A question with buttons. Each button has a key; Enter takes the first one.
Rectangle {
    id: box

    required property var app
    readonly property var buttons: app.choice.buttons ?? []

    function choose(index) {
        app.choose(index)
    }

    visible: buttons.length > 0
    width: Math.min(parent.width - 40, Math.max(Theme.px(420), Math.min(Theme.px(680), content.implicitWidth + Theme.px(40))))
    height: content.implicitHeight + 40
    radius: 8
    color: Theme.paper
    border.color: Theme.accent
    border.width: 2

    Accessible.role: Accessible.Dialog
    Accessible.name: app.choice.text ?? ""

    Keys.onPressed: event => {
        event.accepted = true
        for (let i = 0; i < buttons.length; ++i) {
            const key = buttons[i].key
            if (key === "Esc" ? event.key === Qt.Key_Escape : event.key === key.charCodeAt(0)) {
                choose(i)
                return
            }
        }
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
            choose(0)
    }

    // Clicks must not reach what is behind.
    MouseArea { anchors.fill: parent }

    ColumnLayout {
        id: content
        anchors.centerIn: parent
        width: parent.width - 40
        spacing: Theme.px(16)

        Text {
            Layout.fillWidth: true
            text: box.app.choice.text ?? ""
            color: Theme.ink
            font.pixelSize: Theme.px(15)
            wrapMode: Text.WordWrap
        }
        Row {
            spacing: Theme.px(10)
            Repeater {
                model: box.buttons
                Rectangle {
                    required property var modelData
                    required property int index
                    width: row.implicitWidth + Theme.px(24)
                    height: Theme.px(34)
                    radius: 4
                    color: index === 0 ? Theme.chosen : Theme.paper
                    border.color: Theme.edge
                    Row {
                        id: row
                        anchors.centerIn: parent
                        spacing: Theme.px(8)
                        KeyCap {
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.key
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.label
                            color: Theme.ink
                            font.pixelSize: Theme.px(14)
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: box.choose(parent.index)
                    }
                }
            }
        }
    }
}
