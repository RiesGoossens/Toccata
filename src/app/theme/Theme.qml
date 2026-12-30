pragma Singleton
import QtQuick

// Colours and sizes of the whole interface. The app sets the first five.
QtObject {
    property bool highContrast: false
    property bool dark: false
    property bool darkPaper: false
    property real size: 1
    property bool buttonKeys: true // below the buttons of the toolbars

    function px(n) { return Math.round(n * size) }

    function pick(light, night, contrast) { return highContrast ? contrast : dark ? night : light }
    // For what lies on the score's paper, which can be white in the dark theme.
    function onScore(light, night, contrast) { return highContrast ? contrast : darkPaper ? night : light }

    readonly property color paper: pick("#ffffff", "#282a30", "#000000") // behind most text
    // Title bars and pop-up windows, as in Windows 11.
    readonly property color window: pick("#f3f3f3", "#202020", "#000000")
    readonly property color card: pick("#ffffff", "#2b2b2b", "#000000")
    readonly property color cardEdge: pick("#e5e5e5", "#3a3a3a", "#b0b0b0")
    readonly property color hover: pick("#e9e9e9", "#383838", "#0b3a66")
    readonly property color toolbar: pick("#fafbfc", "#26282d", "#000000")
    readonly property color tabs: pick("#e6e9ed", "#1c1e22", "#000000") // behind the open scores
    readonly property color desk: pick("#c9cdd3", "#141518", "#000000")
    readonly property color ink: pick("#1f2328", "#e8eaed", "#ffffff")
    readonly property color quiet: pick("#57606a", "#b4bbc5", "#e6e6e6")
    readonly property color edge: pick("#d1d9e0", "#4a4f58", "#b0b0b0")
    readonly property color cap: pick("#ffffff", "#33363d", "#202020") // keys and buttons
    readonly property color capEdge: pick("#bcc5cf", "#5f6672", "#b0b0b0")
    readonly property color track: pick("#e6e9ed", "#17181b", "#000000") // what a switch slides in
    readonly property color chosen: pick("#dbe9f8", "#1d3f63", "#0b3a66")
    readonly property color chosenWrite: pick("#fbe3d6", "#5a3018", "#5a3400")
    readonly property color accent: pick("#005ab5", "#7cbcf8", "#ffd60a")
    readonly property color error: pick("#b3261e", "#ffb4a9", "#ffb4a9")
    readonly property color play: pick("#117733", "#7ddc95", "#7dff9b")
    // The mode: a badge with `onBadge` on it, and lines.
    readonly property color edit: pick("#005ab5", "#1a6fc9", "#8ecbff")
    readonly property color write: pick("#b84700", "#c14c00", "#ffb45c")
    readonly property color writeLine: pick("#b84700", "#f0824a", "#ffb45c")
    readonly property color writeText: pick("#a84100", "#ffa06b", "#ffb45c")
    readonly property color onBadge: pick("#ffffff", "#ffffff", "#000000")

    readonly property color scorePaper: onScore("#ffffff", "#1c1c1c", "#000000")
    readonly property color music: onScore("#000000", "#e6e6e6", "#ffffff")
    readonly property color scoreEdit: onScore("#005ab5", "#6cb2f5", "#8ecbff")
    readonly property color scoreWrite: onScore("#b84700", "#ff9a5c", "#ffb45c")
    readonly property color scorePlay: onScore("#117733", "#7ddc95", "#7dff9b")
    // Safe for the common kinds of colour blindness. The status bar names the voice and the warning too.
    readonly property color voice2: onScore("#0b5fa5", "#7cbcf8", "#8ecbff")
    readonly property color voice3: onScore("#00704a", "#62d6a5", "#7dff9b")
    readonly property color voice4: onScore("#8f3a76", "#f0a3d8", "#ffb3e6")
    readonly property color outOfRange: onScore("#c43c00", "#ff9d5c", "#ff9d5c")
}
