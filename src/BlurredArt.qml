import QtQuick
import QtQuick.Effects

// A picture as a soft wash of its colors, behind what's drawn over it.
Item {
    id: wash

    property string source
    property real strength: 0.2

    Image {
        id: art
        anchors.fill: parent
        source: wash.source
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        sourceSize: Qt.size(160, 160)
        visible: false
    }
    MultiEffect {
        anchors.fill: parent
        source: art
        autoPaddingEnabled: false
        blurEnabled: true
        blur: 1.0
        blurMax: 64
        saturation: 0.1
        opacity: art.status === Image.Ready && wash.source !== "" ? wash.strength : 0
        Behavior on opacity { NumberAnimation { duration: 300 } }
    }
}
