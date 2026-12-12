import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Effects

// A library as a card on the page: its picture or initials, its name and
// size. Clicking opens it; the button over the picture plays it.
Item {
    id: card

    property string name
    property string path
    property string art
    property int count
    property bool favorite: false
    signal opened()
    signal played()
    signal menuRequested()

    readonly property real textScale: textSize.scale
    readonly property color secondary: theme.colors.dark_foreground || Qt.alpha(theme.foreground, 0.6)
    readonly property bool hovered: hover.containsMouse || playButton.hovered

    implicitHeight: column.implicitHeight

    MouseArea {
        id: hover
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => mouse.button === Qt.RightButton ? card.menuRequested() : card.opened()
    }

    Column {
        id: column
        width: parent.width
        spacing: 8

        Item {
            width: parent.width
            height: width

            LibraryThumb {
                id: picture
                anchors.fill: parent
                name: card.name
                source: card.art
                radius: theme.radius
                pixelSize: Math.round(width * 0.26)
                scale: card.hovered ? 1.03 : 1
                Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                layer.enabled: true
                layer.effect: MultiEffect {
                    shadowEnabled: true
                    shadowBlur: 0.7
                    shadowOpacity: card.hovered ? (theme.light ? 0.22 : 0.5) : (theme.light ? 0.12 : 0.3)
                    shadowVerticalOffset: 4
                    autoPaddingEnabled: true
                }
            }
            Glyph {
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 8
                visible: card.favorite
                glyph: "star"
                size: Math.round(16 * card.textScale)
                color: theme.accent
            }
            // The one round thing: a circle at any rounding.
            RoundButton {
                id: playButton
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 8
                width: Math.round(44 * card.textScale)
                height: width
                opacity: card.hovered ? 1 : 0
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: 140 } }
                highlighted: true
                focusPolicy: Qt.NoFocus
                Material.elevation: 2
                icon.source: "qrc:/icons/play.svg"
                icon.width: Math.round(20 * card.textScale)
                icon.height: Math.round(20 * card.textScale)
                icon.color: theme.accentForeground
                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("Play %1").arg(card.name)
                onClicked: card.played()
            }
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignLeft
            text: card.name
            elide: Text.ElideRight
            font.weight: Font.DemiBold
            color: card.hovered ? (theme.colors.bright_foreground || theme.foreground) : theme.foreground
        }
        Label {
            width: parent.width
            topPadding: -6
            horizontalAlignment: Text.AlignLeft
            text: qsTr("%Ln tracks", "", card.count)
            elide: Text.ElideRight
            color: card.secondary
            font.pixelSize: Math.round(12 * card.textScale)
        }
    }
}
