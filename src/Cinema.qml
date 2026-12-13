import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Effects
import QtQuick.Layouts

// The playing track alone, filling the screen: its cover large over a slow,
// deep blur of itself, its name, and the controls. While the music plays and
// the pointer rests, everything but the cover, the name and the progress
// steps back, and so does the pointer.
Rectangle {
    id: cinema

    // Shown fades it in; Main.qml makes the window full screen around it.
    property bool shown: false
    // Texts Main.qml words, for the sleep timer and leveling buttons.
    property string sleepTip
    property string sleepLabel
    property string gainTip
    signal closeRequested()

    property bool idle: false
    readonly property bool wide: width > height * 1.15
    readonly property color secondary: theme.colors.dark_foreground || Qt.alpha(theme.foreground, 0.6)
    readonly property int margin: px(wide ? 72 : 40)
    readonly property real coverSize: wide ? Math.max(px(200), Math.min(height * 0.56, (width - margin * 2) * 0.42, 720))
                                           : Math.max(px(160), Math.min(width - margin * 2, height * 0.4, 560))
    readonly property real infoWidth: wide ? Math.min(big(600), width - margin * 2 - coverSize - stage.columnSpacing)
                                           : Math.min(width - margin * 2, big(560))
    readonly property real chrome: idle ? 0 : 1
    // The cover, the name and the controls grow with a big screen.
    readonly property real zoom: Math.max(1, Math.min(1.6, height / 900))

    function px(n) {
        return Math.round(n * textSize.scale)
    }

    function big(n) {
        return Math.round(n * textSize.scale * zoom)
    }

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

    // Brings the controls and the pointer back for a while.
    function wake() {
        idle = false
        rest.restart()
    }

    color: theme.background
    opacity: shown ? 1 : 0
    visible: opacity > 0
    clip: true
    Behavior on opacity { NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }

    onShownChanged: if (shown) wake()

    Timer {
        id: rest
        interval: 3000
        running: cinema.shown && backend.playing && !cinema.idle
        onTriggered: cinema.idle = true
    }
    Connections {
        target: backend
        function onCurrentChanged() { cinema.wake() }
        function onPlayingChanged() { cinema.wake() }
    }

    // Any movement wakes the controls; the pointer hides with them.
    HoverHandler {
        cursorShape: cinema.idle ? Qt.BlankCursor : Qt.ArrowCursor
        onPointChanged: cinema.wake()
    }
    MouseArea {
        anchors.fill: parent
        onClicked: cinema.wake()
        onDoubleClicked: cinema.closeRequested()
    }

    // The cover, blurred to a wash of its colors, drifting slowly; a new
    // cover fades in over the last one.
    Item {
        id: backdrop
        anchors.fill: parent

        property bool first: true

        function show(url) {
            backdrop.first = !backdrop.first
            if (backdrop.first)
                firstArt.source = url
            else
                secondArt.source = url
        }

        Component.onCompleted: firstArt.source = backend.artUrl
        Connections {
            target: backend
            function onArtChanged() { backdrop.show(backend.artUrl) }
        }

        Image {
            id: firstArt
            anchors.fill: drift
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            sourceSize: Qt.size(96, 96)
            visible: false
        }
        Image {
            id: secondArt
            anchors.fill: drift
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            sourceSize: Qt.size(96, 96)
            visible: false
        }

        Item {
            id: drift
            anchors.centerIn: parent
            width: parent.width * 1.25
            height: parent.height * 1.25
            transformOrigin: Item.Center

            SequentialAnimation on scale {
                running: cinema.visible && backend.playing
                loops: Animation.Infinite
                NumberAnimation { from: 1; to: 1.14; duration: 24000; easing.type: Easing.InOutSine }
                NumberAnimation { from: 1.14; to: 1; duration: 24000; easing.type: Easing.InOutSine }
            }
            SequentialAnimation on rotation {
                running: cinema.visible && backend.playing
                loops: Animation.Infinite
                NumberAnimation { from: -2; to: 2; duration: 31000; easing.type: Easing.InOutSine }
                NumberAnimation { from: 2; to: -2; duration: 31000; easing.type: Easing.InOutSine }
            }

            MultiEffect {
                anchors.fill: parent
                source: firstArt
                autoPaddingEnabled: false
                blurEnabled: true
                blur: 1.0
                blurMax: 64
                saturation: 0.35
                opacity: backdrop.first && firstArt.status === Image.Ready && firstArt.source != "" ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 900; easing.type: Easing.InOutQuad } }
            }
            MultiEffect {
                anchors.fill: parent
                source: secondArt
                autoPaddingEnabled: false
                blurEnabled: true
                blur: 1.0
                blurMax: 64
                saturation: 0.35
                opacity: !backdrop.first && secondArt.status === Image.Ready && secondArt.source != "" ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 900; easing.type: Easing.InOutQuad } }
            }
        }

        // A veil in the theme's background, deeper at the edges, so the
        // text reads over any cover.
        Rectangle {
            anchors.fill: parent
            color: Qt.alpha(theme.background, theme.light ? 0.42 : 0.5)
        }
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.alpha(theme.background, 0.55) }
                GradientStop { position: 0.22; color: Qt.alpha(theme.background, 0) }
                GradientStop { position: 0.7; color: Qt.alpha(theme.background, 0) }
                GradientStop { position: 1.0; color: Qt.alpha(theme.background, 0.75) }
            }
        }
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Qt.alpha(theme.background, 0.4) }
                GradientStop { position: 0.25; color: Qt.alpha(theme.background, 0) }
                GradientStop { position: 0.75; color: Qt.alpha(theme.background, 0) }
                GradientStop { position: 1.0; color: Qt.alpha(theme.background, 0.4) }
            }
        }
    }

    // Across the top: the library, the sleep timer and leveling, and the way
    // back to the window.
    RowLayout {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: cinema.px(20)
        anchors.leftMargin: cinema.margin / 2
        anchors.rightMargin: cinema.margin / 2
        spacing: 4
        opacity: cinema.chrome
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 400 } }

        Glyph {
            glyph: "music"
            size: 16
            color: cinema.secondary
        }
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 6
            horizontalAlignment: Text.AlignLeft
            text: backend.libraryName
            color: cinema.secondary
            font.pixelSize: cinema.px(13)
            elide: Text.ElideRight
        }
        Label {
            visible: backend.sleepMinutes !== 0
            text: cinema.sleepLabel
            color: theme.accent
            font.pixelSize: cinema.px(12)
            font.bold: true
        }
        IconButton {
            glyph: "sleep"
            size: 18
            icon.color: backend.sleepMinutes !== 0 ? theme.accent : cinema.secondary
            tip: cinema.sleepTip
            onClicked: backend.cycleSleep()
        }
        IconButton {
            glyph: "gain"
            size: 18
            icon.color: backend.replayGain !== 0 ? theme.accent : cinema.secondary
            tip: cinema.gainTip
            onClicked: backend.cycleReplayGain()
        }
        IconButton {
            objectName: "cinemaClose"
            Layout.leftMargin: 6
            glyph: "fullscreen-exit"
            size: 20
            icon.color: theme.foreground
            tip: qsTr("Leave full screen (Esc)")
            onClicked: cinema.closeRequested()
        }
    }

    // The cover beside its name and the controls when the screen is wide,
    // above them when it isn't.
    GridLayout {
        id: stage
        anchors.centerIn: parent
        anchors.verticalCenterOffset: cinema.wide ? 0 : -cinema.big(8)
        columns: cinema.wide ? 2 : 1
        columnSpacing: cinema.wide ? Math.min(cinema.big(80), cinema.width * 0.05) : 0
        rowSpacing: cinema.big(32)
        scale: cinema.shown ? 1 : 0.96
        Behavior on scale { NumberAnimation { duration: 420; easing.type: Easing.OutCubic } }

        // The cover, over a glow of its own colors; it settles back a
        // little while paused.
        Item {
            Layout.preferredWidth: cinema.coverSize
            Layout.preferredHeight: cinema.coverSize
            Layout.alignment: Qt.AlignHCenter | Qt.AlignVCenter

            MultiEffect {
                anchors.centerIn: parent
                width: parent.width * 0.92
                height: parent.height * 0.92
                source: glowArt
                // Room around it for the glow to spread and fade.
                autoPaddingEnabled: true
                blurEnabled: true
                blur: 1.0
                blurMax: 64
                blurMultiplier: 2.5
                saturation: 0.6
                brightness: theme.light ? 0 : 0.1
                opacity: glowArt.status === Image.Ready && backend.artUrl !== "" ? (theme.light ? 0.55 : 0.75) : 0
                scale: art.scale
                Behavior on opacity { NumberAnimation { duration: 600 } }
            }
            Image {
                id: glowArt
                anchors.fill: parent
                source: backend.artUrl
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                sourceSize: Qt.size(64, 64)
                visible: false
            }

            Item {
                id: art
                anchors.fill: parent
                scale: backend.playing ? 1 : 0.93
                Behavior on scale { NumberAnimation { duration: 520; easing.type: Easing.OutBack; easing.overshoot: 1.2 } }

                layer.enabled: true
                layer.effect: MultiEffect {
                    shadowEnabled: true
                    shadowColor: "black"
                    shadowBlur: 1.0
                    shadowOpacity: theme.light ? 0.3 : 0.55
                    shadowVerticalOffset: cinema.big(18)
                }

                CoverArt {
                    objectName: "cinemaArt"
                    anchors.fill: parent
                    source: backend.artUrl
                    radius: theme.radius > 0 ? Math.max(theme.radius, 10) : 0
                }
            }
        }

        ColumnLayout {
            Layout.preferredWidth: cinema.infoWidth
            Layout.maximumWidth: cinema.infoWidth
            Layout.alignment: Qt.AlignHCenter | Qt.AlignVCenter
            spacing: 0

            readonly property int align: cinema.wide ? Text.AlignLeft : Text.AlignHCenter

            Label {
                Layout.fillWidth: true
                horizontalAlignment: parent.align
                text: (backend.playing ? qsTr("Now playing") : qsTr("Paused"))
                      + (backend.queueSize > 1 ? "  ·  " + qsTr("%1 of %2").arg(cinema.count(backend.queuePosition + 1))
                                                                           .arg(cinema.count(backend.queueSize))
                                               : "")
                color: theme.accent
                font.pixelSize: cinema.big(12)
                font.bold: true
                font.letterSpacing: 1.6
                font.capitalization: Font.AllUppercase
                elide: Text.ElideRight
            }
            Label {
                objectName: "cinemaTitle"
                Layout.fillWidth: true
                Layout.topMargin: cinema.big(10)
                horizontalAlignment: parent.align
                text: backend.currentPath !== "" ? backend.currentTitle : qsTr("Nothing playing")
                color: theme.foreground
                font.pixelSize: cinema.big(cinema.wide ? 44 : 34)
                font.weight: Font.Bold
                font.letterSpacing: -0.5
                lineHeight: 1.05
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: cinema.big(10)
                horizontalAlignment: parent.align
                visible: text !== ""
                text: backend.currentArtist
                color: Qt.alpha(theme.foreground, 0.88)
                font.pixelSize: cinema.big(20)
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: cinema.big(4)
                horizontalAlignment: parent.align
                visible: text !== ""
                text: backend.currentAlbum
                color: cinema.secondary
                font.pixelSize: cinema.big(15)
                elide: Text.ElideRight
            }

            // The progress, which stays while the rest steps back. Timelines
            // and playback controls read left to right in every language.
            SeekBar {
                objectName: "cinemaSeek"
                Layout.fillWidth: true
                Layout.topMargin: cinema.big(34)
                // The track lines up with the text; its padding hangs out.
                Layout.leftMargin: -leftPadding
                Layout.rightMargin: -rightPadding
                LayoutMirroring.enabled: false
                from: 0
                to: Math.max(1, backend.duration)
                value: backend.position
                enabled: backend.duration > 0
                onMoved: backend.seek(value)
            }
            RowLayout {
                Layout.fillWidth: true
                LayoutMirroring.enabled: false
                LayoutMirroring.childrenInherit: true
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: cinema.clock(backend.position)
                    color: cinema.secondary
                    font.pixelSize: cinema.big(12)
                    font.features: { "tnum": 1 }
                }
                Label {
                    horizontalAlignment: Text.AlignRight
                    text: backend.duration > 0 ? "−" + cinema.clock(backend.duration - backend.position) : ""
                    color: cinema.secondary
                    font.pixelSize: cinema.big(12)
                    font.features: { "tnum": 1 }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: cinema.big(18)
                LayoutMirroring.enabled: false
                LayoutMirroring.childrenInherit: true
                spacing: cinema.big(10)
                opacity: cinema.idle ? 0.0 : 1
                Behavior on opacity { NumberAnimation { duration: 400 } }

                IconButton {
                    glyph: "shuffle"
                    size: Math.round(20 * cinema.zoom)
                    icon.color: backend.shuffle ? theme.accent : cinema.secondary
                    tip: qsTr("Shuffle (S)")
                    onClicked: backend.shuffle = !backend.shuffle
                }
                Item { Layout.fillWidth: true }
                IconButton {
                    glyph: "previous"
                    size: Math.round(28 * cinema.zoom)
                    tip: qsTr("Previous (P)")
                    onClicked: backend.previous()
                }
                RoundButton {
                    objectName: "cinemaPlay"
                    Layout.preferredWidth: cinema.big(76)
                    Layout.preferredHeight: cinema.big(76)
                    Layout.leftMargin: cinema.big(10)
                    Layout.rightMargin: cinema.big(10)
                    highlighted: true
                    focusPolicy: Qt.NoFocus
                    Material.elevation: 0
                    icon.source: backend.playing ? "qrc:/icons/pause.svg" : "qrc:/icons/play.svg"
                    icon.width: Math.round(30 * cinema.zoom)
                    icon.height: Math.round(30 * cinema.zoom)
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
                    size: Math.round(28 * cinema.zoom)
                    tip: qsTr("Next (N)")
                    onClicked: backend.next()
                }
                Item { Layout.fillWidth: true }
                IconButton {
                    glyph: backend.repeat === 2 ? "repeat-one" : "repeat"
                    size: Math.round(20 * cinema.zoom)
                    icon.color: backend.repeat !== 0 ? theme.accent : cinema.secondary
                    tip: backend.repeat === 2 ? qsTr("Repeating this track (R)")
                       : backend.repeat === 1 ? qsTr("Repeating the library (R)")
                       : qsTr("Repeat (R)")
                    onClicked: backend.cycleRepeat()
                }
            }
        }
    }

    // Along the bottom: what plays next, and the volume.
    RowLayout {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: cinema.px(22)
        anchors.leftMargin: cinema.margin / 2
        anchors.rightMargin: cinema.margin / 2
        spacing: 12
        opacity: cinema.chrome
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 400 } }

        // Row 1 of the queue is the next track. Row 0 takes no room, so
        // the view makes only the row it shows.
        ListView {
            objectName: "cinemaNext"
            Layout.fillWidth: true
            Layout.preferredHeight: cinema.px(40)
            interactive: false
            cacheBuffer: 0
            clip: true
            model: backend.upNext
            visible: backend.upNext.count > 1
            delegate: ColumnLayout {
                required property int index
                required property string title
                required property string subtitle
                width: ListView.view.width
                height: index === 1 ? implicitHeight : 0
                visible: index === 1
                spacing: 1

                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: qsTr("Next")
                    color: cinema.secondary
                    font.pixelSize: cinema.px(11)
                    font.bold: true
                    font.letterSpacing: 1.2
                    font.capitalization: Font.AllUppercase
                }
                Label {
                    Layout.fillWidth: true
                    Layout.maximumWidth: cinema.width * 0.45
                    horizontalAlignment: Text.AlignLeft
                    text: subtitle !== "" ? title + "  —  " + subtitle : title
                    color: Qt.alpha(theme.foreground, 0.85)
                    font.pixelSize: cinema.px(13)
                    elide: Text.ElideRight
                }
            }
        }
        Item {
            Layout.fillWidth: true
            visible: backend.upNext.count <= 1
        }
        IconButton {
            glyph: backend.muted || backend.volume === 0 ? "mute" : "volume"
            size: 18
            icon.color: cinema.secondary
            tip: qsTr("Mute (M)")
            onClicked: backend.muted = !backend.muted
        }
        SeekBar {
            Layout.preferredWidth: cinema.px(140)
            from: 0
            to: 1
            value: backend.muted ? 0 : backend.volume
            onMoved: backend.volume = value
        }
    }
}
