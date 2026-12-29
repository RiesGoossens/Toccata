import QtQuick
import QtQuick.Controls.Basic
import Toccata

TextField {
    font.pixelSize: Theme.px(16)
    color: Theme.ink
    placeholderTextColor: Theme.quiet
    selectByMouse: true
    Accessible.name: placeholderText
}
