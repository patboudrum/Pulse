import QtQuick.Controls.Basic

// An Action that can also print its shortcut for menus and tooltips: "Ctrl+Left" → "Ctrl+←".
Action {
    // Name without the state it happens to be in (the repeat command reads "Repeat: all"): for lists.
    property string label: text
    readonly property string shortcutText: {
        const s = shortcut
        if (typeof s !== "string")
            return ""
        return s.replace("Left", "←").replace("Right", "→").replace("Up", "↑").replace("Down", "↓")
    }
}
