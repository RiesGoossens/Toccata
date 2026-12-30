import QtQuick
import QtQuick.Layouts
import Toccata

// Waits for the new keys of an action. The app reads them, so that any key can be used.
FocusScope {
    id: box

    required property var app
    readonly property var keys: app.keys

    function begin() {
        forceActiveFocus()
        speak()
    }
    function speak() {
        Accessible.announce((keys.captureKeys || title.text) + ". " + keys.captureMessage, Accessible.Assertive)
    }

    implicitWidth: Theme.px(460)
    implicitHeight: content.implicitHeight + Theme.px(48) + strip.implicitHeight

    Accessible.role: Accessible.Dialog
    Accessible.name: title.text

    Connections {
        target: box.keys
        function onCaptureChanged() { if (box.keys.capturing) box.speak() }
    }

    Rectangle { anchors.fill: parent; anchors.bottomMargin: strip.height; color: Theme.card }
    ColumnLayout {
        id: content
        x: Theme.px(24)
        y: Theme.px(24)
        width: parent.width - 2 * x
        spacing: Theme.px(12)
        Text {
            id: title
            Layout.fillWidth: true
            text: qsTr("Press the new key for “%1”").arg(box.keys.captureTitle)
            color: Theme.ink
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.px(16)
            font.bold: true
        }
        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: box.keys.captureKeys || "…"
            color: Theme.accent
            font.pixelSize: Theme.px(26)
            font.bold: true
        }
        Text {
            Layout.fillWidth: true
            text: box.keys.captureMessage
            color: Theme.ink
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.px(14)
        }
    }
    DialogButtons {
        id: strip
        anchors.bottom: parent.bottom
        width: parent.width
        buttons: box.keys.canSave ? [{ label: qsTr("Save"), key: "Enter" }, { label: qsTr("Cancel"), key: "Esc" }] : [{ label: qsTr("Cancel"), key: "Esc" }]
        onChosen: index => box.keys.canSave && index === 0 ? box.keys.saveCapture() : box.keys.cancelCapture()
    }
}
