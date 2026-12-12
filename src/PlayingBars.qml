import QtQuick

// Three bars that bounce while the track plays, and rest while it's paused.
Item {
    id: bars

    property bool running: false
    property color color: theme.accent
    implicitWidth: 15
    implicitHeight: 14

    Repeater {
        model: 3
        delegate: Rectangle {
            id: bar
            required property int index
            x: index * 5
            y: bars.height - height
            width: 3
            height: bars.height * (index === 1 ? 0.7 : 0.4)
            radius: 1
            color: bars.color

            SequentialAnimation on height {
                running: bars.running
                loops: Animation.Infinite
                NumberAnimation { to: bars.height; duration: 260 + bar.index * 70; easing.type: Easing.OutQuad }
                NumberAnimation { to: bars.height * 0.25; duration: 300 + bar.index * 50; easing.type: Easing.InOutQuad }
                NumberAnimation { to: bars.height * 0.7; duration: 220 + bar.index * 60; easing.type: Easing.OutQuad }
                NumberAnimation { to: bars.height * 0.35; duration: 280; easing.type: Easing.InOutQuad }
            }
        }
    }
}
