import QtQuick
import QtQuick.Controls

// A thin bar that fills with the accent and shows its handle when the
// pointer is on it, so it stays quiet while music plays.
Slider {
    id: bar

    focusPolicy: Qt.NoFocus
    hoverEnabled: true
    padding: 6
    implicitHeight: 20
    readonly property bool active: enabled && (hovered || pressed)

    background: Item {
        x: bar.leftPadding
        y: bar.topPadding + bar.availableHeight / 2 - height / 2
        width: bar.availableWidth
        height: bar.active ? 5 : 4
        Behavior on height { NumberAnimation { duration: 120 } }

        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: Qt.alpha(theme.foreground, 0.16)
        }
        // Anchored, so it grows from the right in a right-to-left language.
        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: bar.position * parent.width
            radius: height / 2
            color: bar.active ? theme.accent : Qt.alpha(theme.foreground, 0.85)
        }
    }

    handle: Rectangle {
        x: bar.leftPadding + bar.visualPosition * bar.availableWidth - width / 2
        y: bar.topPadding + bar.availableHeight / 2 - height / 2
        width: 13
        height: 13
        radius: width / 2
        color: theme.foreground
        opacity: bar.active ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 120 } }
    }
}
