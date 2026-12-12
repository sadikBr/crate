import QtQuick
import QtQuick.Controls.impl
import QtQuick.Effects

// A cover: the picture when there is one, faded in as it loads, and a tinted
// placeholder with a note while there isn't.
Item {
    id: cover

    property string source
    property real radius: 0
    readonly property bool loaded: source !== "" && image.status === Image.Ready

    Rectangle {
        anchors.fill: parent
        radius: cover.radius
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.alpha(theme.accent, 0.38) }
            GradientStop { position: 1; color: Qt.alpha(theme.accent, 0.08) }
        }
        border.color: Qt.alpha(theme.foreground, 0.08)

        IconImage {
            anchors.centerIn: parent
            source: "qrc:/icons/music.svg"
            sourceSize: Qt.size(Math.round(cover.width * 0.4), Math.round(cover.width * 0.4))
            color: Qt.alpha(theme.foreground, 0.65)
        }
    }

    Image {
        id: image
        anchors.fill: parent
        source: cover.source
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        // Decoded at the size it's shown, not the file's, which can be huge.
        sourceSize: Qt.size(Math.max(64, Math.round(cover.width * 2)), Math.max(64, Math.round(cover.height * 2)))
        opacity: cover.loaded ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 220 } }

        layer.enabled: cover.radius > 0
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }
    }

    Item {
        id: mask
        anchors.fill: parent
        visible: false
        layer.enabled: true
        Rectangle {
            anchors.fill: parent
            radius: cover.radius
            color: "black"
        }
    }
}
