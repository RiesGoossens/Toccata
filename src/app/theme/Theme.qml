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
    // Safe for the common kinds of colour blindness. The status bar names the voice and the warning too.
    readonly property color voice2: highContrast ? "#8ecbff" : "#0b5fa5"
    readonly property color voice3: highContrast ? "#7dff9b" : "#00704a"
    readonly property color voice4: highContrast ? "#ffb3e6" : "#8f3a76"
    readonly property color outOfRange: highContrast ? "#ff9d5c" : "#c43c00"
    readonly property color music: highContrast ? "#ffffff" : "#000000"
}
