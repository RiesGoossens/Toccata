import QtQuick
import QtQuick.Controls.Basic
import Toccata

// A card with the keys that can come next, such as those after the key for markings. It appears only
// after a moment, so that whoever knows the keys does not see it.
Rectangle {
    id: guide

    required property var app
    required property bool wanted
    required property rect room // of the score
    required property rect away // what it should not cover: the cursor
    property bool shown: false

    // At the top, or at the bottom if it would cover the cursor there. Where both are too small, it
    // takes the larger one and its keys scroll.
    readonly property real margin: Theme.px(12)
    readonly property real full: title.y + title.height + margin + grid.rows * Theme.px(28) + Theme.px(14)
    readonly property bool beside: away.x > x + width || away.x + away.width < x
    readonly property real above: beside ? room.height - 2 * margin : away.y - room.y - 1.5 * margin
    readonly property real below: room.y + room.height - away.y - away.height - 1.5 * margin
    readonly property bool low: above < full && below > above
    readonly property var keys: shown ? app.hints : []
    readonly property int columns: Math.max(1, Math.min(4, Math.ceil(keys.length / 6), Math.floor((room.width - Theme.px(80)) / column)))
    readonly property real column: Theme.px(176)

    onWantedChanged: {
        shown = false
        if (wanted)
            wait.restart()
        else
            wait.stop()
    }
    Timer { id: wait; interval: 250; onTriggered: guide.shown = guide.wanted }

    objectName: "guide"
    visible: shown && wanted
    x: Math.round(room.x + (room.width - width) / 2)
    y: Math.round(low ? room.y + room.height - height - margin : room.y + margin)
    width: columns * column + Theme.px(32)
    height: Math.floor(Math.min(full, room.height - 2 * margin, Math.max(Theme.px(110), low ? below : above)))
    radius: Theme.px(12)
    color: Theme.card
    border.color: Theme.edge

    Accessible.role: Accessible.Grouping
    Accessible.name: app.pendingTitle

    // A soft shadow, without effects that not every computer can draw.
    Repeater {
        model: Theme.highContrast ? 0 : 6
        Rectangle {
            required property int index
            z: -1
            anchors.fill: parent
            anchors.margins: -index
            anchors.topMargin: 2 - index
            anchors.bottomMargin: -index - 3
            radius: guide.radius + index
            color: Qt.rgba(0, 0, 0, 0.03)
        }
    }
    MouseArea { anchors.fill: parent } // a click here does not go to the score

    Row {
        id: title
        x: Theme.px(16)
        y: Theme.px(14)
        spacing: Theme.px(8)
        KeyCap { anchors.verticalCenter: parent.verticalCenter; text: guide.app.pendingText }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: guide.app.pendingTitle
            color: Theme.ink
            font.pixelSize: Theme.px(14)
            font.weight: Font.DemiBold
        }
    }
    Flickable {
        objectName: "hints"
        x: Theme.px(16)
        y: title.y + title.height + Theme.px(12)
        width: parent.width - 2 * x
        height: parent.height - y - Theme.px(14)
        contentHeight: grid.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.vertical: ScrollBar { policy: parent.contentHeight > parent.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff; focusPolicy: Qt.NoFocus }
        Grid {
            id: grid
            columns: guide.columns
            flow: Grid.TopToBottom
            rows: Math.ceil(guide.keys.length / columns)
            Repeater {
                model: guide.keys
                Item {
                    id: hint
                    required property var modelData
                    width: guide.column
                    height: Theme.px(28)
                    Row {
                        id: caps
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Theme.px(4)
                        Repeater {
                            model: hint.modelData.keys
                            KeyCap {
                                required property var modelData
                                text: modelData.text
                                clickable: modelData.key !== "1-9"
                                onClicked: guide.app.pressKey(modelData.key)
                            }
                        }
                    }
                    Text {
                        x: Math.max(Theme.px(38), caps.width + Theme.px(8)) // the names stand below each other
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - x - Theme.px(8)
                        text: hint.modelData.label
                        elide: Text.ElideRight
                        color: Theme.ink
                        font.pixelSize: Theme.px(13)
                    }
                }
            }
        }
    }
}
