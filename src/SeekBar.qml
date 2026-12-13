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
    // A passage marked on the bar, in its values: A alone, or A to B.
    property real markStart: -1
    property real markEnd: -1
    function along(v) {
        return to > from ? Math.max(0, Math.min(1, (v - from) / (to - from))) : 0
    }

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
        // The passage, over the track, with a tick at each end.
        Rectangle {
            visible: bar.markStart >= 0 && bar.markEnd >= 0
            x: bar.along(bar.markStart) * parent.width
            width: Math.max(2, (bar.along(bar.markEnd) - bar.along(bar.markStart)) * parent.width)
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            radius: height / 2
            color: Qt.alpha(theme.accent, 0.55)
        }
        Repeater {
            model: [bar.markStart, bar.markEnd]
            delegate: Rectangle {
                required property real modelData
                visible: modelData >= 0
                x: bar.along(modelData) * parent.width - width / 2
                anchors.verticalCenter: parent.verticalCenter
                width: 2
                height: 12
                radius: 1
                color: theme.accent
            }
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
