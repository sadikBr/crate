import QtQuick
import QtQuick.Controls

// A library's picture in the tree: its cover when it has one, and otherwise
// its initials on a color of the theme's own, the same color each time.
Item {
    id: thumb

    property string name
    property string source
    property real radius: 0
    property int pixelSize: 12
    // An icon in place of the initials, for the page's own lists.
    property string glyph

    readonly property var tints: [theme.colors.blue, theme.colors.green, theme.colors.magenta,
                                    theme.colors.orange, theme.colors.cyan, theme.colors.yellow,
                                    theme.colors.red].filter(c => c !== undefined && c !== "")
    // A color of its own, in place of the one from the name.
    property color fixedTint: "transparent"
    readonly property color tint: {
        if (fixedTint.a > 0)
            return fixedTint
        if (tints.length === 0)
            return theme.accent
        let hash = 0
        for (let i = 0; i < name.length; ++i)
            hash = (hash * 31 + name.charCodeAt(i)) % 1000003
        return tints[hash % tints.length]
    }

    // "Khalid Al-Jalil" is KA, "Quran" is Q; words that start with a digit
    // (track or year prefixes) are skipped while there are others.
    function initials(text) {
        const words = text.split(/\s+/).filter(w => w.length > 0)
        const lettered = words.filter(w => !/^[0-9]/.test(w))
        const use = lettered.length > 0 ? lettered : words
        return use.slice(0, 2).map(w => String.fromCodePoint(w.codePointAt(0)).toLocaleUpperCase()).join("")
    }

    Rectangle {
        anchors.fill: parent
        radius: thumb.radius
        visible: !cover.loaded
        color: Qt.alpha(thumb.tint, 0.18)
        border.color: Qt.alpha(thumb.tint, 0.28)

        Glyph {
            anchors.centerIn: parent
            visible: thumb.glyph !== ""
            glyph: thumb.glyph
            size: Math.round(thumb.width * 0.42)
            color: thumb.tint
        }
        Label {
            anchors.centerIn: parent
            visible: thumb.glyph === ""
            text: thumb.initials(thumb.name)
            color: thumb.tint
            font.pixelSize: thumb.pixelSize
            font.weight: Font.DemiBold
        }
    }

    CoverArt {
        id: cover
        anchors.fill: parent
        source: thumb.source
        radius: thumb.radius
        visible: loaded
    }
}
