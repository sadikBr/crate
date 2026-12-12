import QtQuick
import QtQuick.Controls.impl

// One of the app's icons, tinted, for where it shows rather than acts.
IconImage {
    property string glyph
    property int size: 20

    source: glyph !== "" ? "qrc:/icons/" + glyph + ".svg" : ""
    sourceSize: Qt.size(size, size)
    color: theme.foreground
}
