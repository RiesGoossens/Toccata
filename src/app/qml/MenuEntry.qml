import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Toccata

// One line of a menu, with the user's own key for it. What it says is looked up when its menu opens.
MenuItem {
    id: entry

    required property var app
    required property int place
    property var info: app.menuItem(place)

    function look() { info = app.menuItem(place) }

    text: info.title
    enabled: !info.reason
    implicitWidth: Theme.px(330)
    implicitHeight: Theme.px(30)
    padding: 0
    leftPadding: Theme.px(10)
    rightPadding: Theme.px(12)
    font.pixelSize: Theme.px(13)
    onTriggered: app.runAction(info.action)

    // Only read by eye: a screen reader gets the same from here.
    Accessible.name: info.title
    Accessible.description: info.reason || info.keys
    Accessible.checkable: info.checkable
    Accessible.checked: info.checked

    contentItem: RowLayout {
        spacing: Theme.px(8)
        Text {
            Layout.preferredWidth: Theme.px(14)
            text: entry.info.checked ? "✓" : ""
            color: Theme.accent
            font.pixelSize: Theme.px(13)
            font.bold: true
            Accessible.ignored: true
        }
        Text {
            Layout.fillWidth: true
            text: entry.text
            color: entry.enabled ? Theme.ink : Theme.quiet
            opacity: entry.enabled ? 1 : 0.7
            elide: Text.ElideRight
            font.pixelSize: Theme.px(13)
            Accessible.ignored: true
        }
        Text {
            text: entry.info.keys
            color: Theme.quiet
            font.pixelSize: Theme.px(12)
            Accessible.ignored: true
        }
    }
    background: Rectangle {
        color: entry.highlighted ? Theme.chosen : "transparent"
        radius: Theme.px(4)
        border.width: entry.highlighted && Theme.highContrast ? 1 : 0
        border.color: Theme.accent
    }
}
