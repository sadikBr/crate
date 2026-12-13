import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The playback controls over the seek bar, in the now-playing bar and, more
// tightly, in the mini player. Playback controls and timelines read left to
// right in every language.
ColumnLayout {
    id: transport

    // The mini player's: smaller, and without names for the tests to find,
    // which go to the bar's.
    property bool compact: false
    readonly property real textScale: textSize.scale
    readonly property color secondary: theme.colors.dark_foreground || Qt.alpha(theme.foreground, 0.6)

    function clock(ms) {
        void translator.language
        const locale = Qt.locale()
        const total = Math.max(0, Math.floor(ms / 1000))
        const hours = Math.floor(total / 3600)
        const minutes = Math.floor(total % 3600 / 60)
        const seconds = total % 60
        const number = n => n.toLocaleString(locale, 'f', 0)
        const two = n => (n < 10 ? locale.zeroDigit : "") + number(n)
        return hours > 0 ? number(hours) + ":" + two(minutes) + ":" + two(seconds)
                         : number(minutes) + ":" + two(seconds)
    }

    function count(n) {
        void translator.language
        return n.toLocaleString(Qt.locale(), 'f', 0)
    }

    spacing: 0
    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: true

    RowLayout {
        Layout.alignment: Qt.AlignHCenter
        spacing: transport.compact ? 2 : 6

        IconButton {
            objectName: transport.compact ? "" : "shuffleButton"
            glyph: "shuffle"
            size: transport.compact ? 16 : 18
            active: backend.shuffle
            icon.color: backend.shuffle ? theme.accent : transport.secondary
            tip: qsTr("Shuffle (S)")
            onClicked: backend.shuffle = !backend.shuffle
        }
        IconButton {
            glyph: "previous"
            size: transport.compact ? 18 : 20
            tip: qsTr("Previous (P)")
            onClicked: backend.previous()
        }
        // The one round thing: a circle at any rounding.
        RoundButton {
            objectName: transport.compact ? "" : "playButton"
            Layout.preferredWidth: Math.round((transport.compact ? 42 : 52) * transport.textScale)
            Layout.preferredHeight: Math.round((transport.compact ? 42 : 52) * transport.textScale)
            highlighted: true
            focusPolicy: Qt.NoFocus
            Material.elevation: 0
            icon.source: backend.playing ? "qrc:/icons/pause.svg" : "qrc:/icons/play.svg"
            icon.width: transport.compact ? 18 : 22
            icon.height: transport.compact ? 18 : 22
            icon.color: theme.accentForeground
            scale: pressed ? 0.94 : hovered ? 1.05 : 1
            Behavior on scale { NumberAnimation { duration: 100 } }
            ToolTip.visible: hovered
            ToolTip.delay: 600
            ToolTip.text: qsTr("Play or pause (Space)")
            onClicked: backend.togglePlay()
        }
        IconButton {
            glyph: "next"
            size: transport.compact ? 18 : 20
            tip: qsTr("Next (N)")
            onClicked: backend.next()
        }
        IconButton {
            objectName: transport.compact ? "" : "repeatButton"
            glyph: backend.repeat === 2 ? "repeat-one" : "repeat"
            size: transport.compact ? 16 : 18
            icon.color: backend.repeat !== 0 ? theme.accent : transport.secondary
            tip: backend.repeat === 2 && backend.repeatTimes > 0
                 ? qsTr("Repeating this track %Ln times (R; Shift+R for how many)", "", backend.repeatTimes)
               : backend.repeat === 2 ? qsTr("Repeating this track (R; Shift+R for how many)")
               : backend.repeat === 1 ? qsTr("Repeating the library (R)")
               : qsTr("Repeat (R)")
            onClicked: backend.cycleRepeat()

            // How many times, while it repeats a track a set number.
            Label {
                x: parent.width / 2 + parent.icon.width / 2 - width / 2
                y: parent.height / 2 - parent.icon.height / 2 - height / 2
                visible: backend.repeat === 2 && backend.repeatTimes > 0
                text: transport.count(Math.max(0, backend.repeatTimes - backend.timesPlayed))
                color: theme.accent
                font.pixelSize: Math.round(9 * transport.textScale)
                font.bold: true
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.maximumWidth: 640
        Layout.alignment: Qt.AlignHCenter
        spacing: 10

        Label {
            objectName: transport.compact ? "" : "position"
            Layout.minimumWidth: Math.round(40 * transport.textScale)
            horizontalAlignment: Text.AlignRight
            text: transport.clock(backend.position)
            color: transport.secondary
            font.pixelSize: Math.round(11 * transport.textScale)
        }
        SeekBar {
            objectName: transport.compact ? "" : "seek"
            Layout.fillWidth: true
            from: 0
            to: Math.max(1, backend.duration)
            value: backend.position
            enabled: backend.duration > 0
            onMoved: backend.seek(value)
            markStart: backend.loopStart
            markEnd: backend.loopEnd
        }
        Label {
            Layout.minimumWidth: Math.round(40 * transport.textScale)
            horizontalAlignment: Text.AlignLeft
            text: transport.clock(backend.duration)
            color: transport.secondary
            font.pixelSize: Math.round(11 * transport.textScale)
        }
    }
}
