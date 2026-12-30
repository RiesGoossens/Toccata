import QtQuick
import QtQuick.Controls.Basic
import Toccata

TextField {
    font.pixelSize: Theme.px(16)
    color: Theme.ink
    placeholderTextColor: Theme.quiet
    selectByMouse: true
    padding: Theme.px(8)
    background: Rectangle {
        radius: Theme.px(5)
        color: Theme.cap
        border.color: parent.activeFocus ? Theme.accent : Theme.capEdge
        border.width: parent.activeFocus ? 2 : 1
    }
    Accessible.name: placeholderText
}
