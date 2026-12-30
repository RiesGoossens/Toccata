import QtQuick
import Toccata

// Edit or Write: a switch that slides to the mode you are in, with the key for the other one.
Rectangle {
    id: control

    required property var app
    readonly property real half: Math.max(edit.need, write.need)

    implicitWidth: 2 * half + Theme.px(6)
    implicitHeight: Theme.px(Theme.buttonKeys ? 44 : 32)
    radius: Theme.px(10)
    color: Theme.track
    border.width: Theme.highContrast ? 1 : 0
    border.color: Theme.edge

    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Mode")

    Rectangle {
        x: Theme.px(3) + (control.app.writing ? control.half : 0)
        y: Theme.px(3)
        width: control.half
        height: parent.height - 2 * y
        radius: Theme.px(8)
        color: control.app.writing ? Theme.write : Theme.edit
        Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
    }

    component Side: Item {
        id: side
        required property string icon
        required property string name
        required property bool on
        readonly property var entry: on ? { title: name } : control.app.bar.mode
        readonly property real need: icon.width + label.implicitWidth + Theme.px(2 * 7 + 24) + key.widest
        readonly property color front: on ? Theme.onBadge : Theme.ink
        width: control.half
        height: control.height

        Accessible.role: Accessible.RadioButton
        Accessible.name: name
        Accessible.checked: on
        Accessible.onPressAction: if (!on) control.app.runAction(control.app.bar.mode.action)

        Row {
            id: content
            anchors.centerIn: parent
            spacing: Theme.px(7)
            ToolIcon {
                id: icon
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.px(17)
                height: width
                name: side.icon
                color: side.front
            }
            Text {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                text: side.name
                color: side.front
                font.pixelSize: Theme.px(13)
                font.weight: Font.DemiBold
                Accessible.ignored: true
            }
            KeyCap {
                id: key
                readonly property real widest: Theme.px(32) // kept free, so that nothing moves when the mode changes
                anchors.verticalCenter: parent.verticalCenter
                visible: !side.on && text !== ""
                text: control.app.bar.mode.keys
            }
        }
        MouseArea {
            anchors.fill: parent
            onClicked: if (!side.on) control.app.runAction(control.app.bar.mode.action)
        }
    }
    Side { id: edit; objectName: "editMode"; x: Theme.px(3); icon: "edit"; name: qsTr("Edit"); on: !control.app.writing }
    Side { id: write; objectName: "writeMode"; x: Theme.px(3) + control.half; icon: "write"; name: qsTr("Write"); on: control.app.writing }
}
