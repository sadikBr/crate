import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One of the page's own lists at the top of the sidebar: Favorites, Recent.
Item {
    id: entry

    property string glyph
    property string label
    property string count
    property bool current: false
    signal activated()

    readonly property real textScale: textSize.scale
    readonly property color secondary: theme.colors.dark_foreground || Qt.alpha(theme.foreground, 0.6)

    implicitHeight: Math.round(36 * textScale)

    Rectangle {
        anchors.fill: parent
        anchors.topMargin: 1
        anchors.bottomMargin: 1
        radius: Math.min(4, theme.radius)
        color: entry.current ? (theme.colors.selection || Qt.alpha(theme.accent, 0.2))
             : hover.containsMouse ? Qt.alpha(theme.foreground, 0.05) : "transparent"
        Behavior on color { ColorAnimation { duration: 120 } }

        Rectangle {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: 3
            height: entry.current ? parent.height - 12 : 0
            radius: 1.5
            color: theme.accent
            Behavior on height { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        }
    }
    MouseArea {
        id: hover
        anchors.fill: parent
        hoverEnabled: true
        onClicked: entry.activated()
    }
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 10
        spacing: 12

        Glyph {
            glyph: entry.glyph
            size: Math.round(18 * entry.textScale)
            color: entry.current ? theme.accent : entry.secondary
        }
        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignLeft
            text: entry.label
            elide: Text.ElideRight
            font.weight: entry.current ? Font.DemiBold : Font.Normal
            color: entry.current ? (theme.colors.bright_foreground || theme.foreground) : theme.foreground
        }
        Label {
            visible: entry.count !== ""
            text: entry.count
            color: entry.current ? theme.accent : entry.secondary
            font.pixelSize: Math.round(11 * entry.textScale)
        }
    }
}
