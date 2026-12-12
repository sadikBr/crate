import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A flat button showing one of the app's icons, tinted in the theme's colors:
// the accent while what it toggles is on.
ToolButton {
    id: button

    property string glyph
    property bool active: false
    property int size: 20
    property string tip

    icon.source: "qrc:/icons/" + glyph + ".svg"
    icon.width: size
    icon.height: size
    icon.color: active ? theme.accent : theme.foreground
    focusPolicy: Qt.NoFocus
    Material.roundedScale: theme.radius
    Material.foreground: theme.foreground

    ToolTip.visible: hovered && tip !== ""
    ToolTip.delay: 600
    ToolTip.text: tip
}
