pragma Singleton
import QtQuick

// Colours and sizes of the whole interface. The app sets the first two.
QtObject {
    property bool highContrast: false
    property real size: 1

    function px(n) { return Math.round(n * size) }

    readonly property color paper: highContrast ? "#000000" : "#ffffff"
    readonly property color ink: highContrast ? "#ffffff" : "#1f2328"
    readonly property color quiet: highContrast ? "#e6e6e6" : "#59636e"
    readonly property color edge: highContrast ? "#b0b0b0" : "#d1d9e0"
    readonly property color cap: highContrast ? "#202020" : "#f0f2f4"
    readonly property color chosen: highContrast ? "#0b3a66" : "#dbe9f8"
    readonly property color accent: highContrast ? "#ffd60a" : "#005ab5"
    readonly property color error: highContrast ? "#ffb4a9" : "#b3261e"
    readonly property color edit: highContrast ? "#8ecbff" : "#005ab5"
    readonly property color write: highContrast ? "#ffb45c" : "#b84700"
    readonly property color play: highContrast ? "#7dff9b" : "#117733"
    readonly property color onBadge: highContrast ? "#000000" : "#ffffff"
    readonly property color music: highContrast ? "#ffffff" : "#000000"
}
