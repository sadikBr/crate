import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Shapes

// The playing track alone, full screen, like a film's title card: the cover
// spread dark behind everything and floating large in front, lit in its own
// colors, with the name set big beside it, between black bars. While the
// music plays and the pointer rests, the controls and the pointer leave the
// picture to the cover, the name and a line of progress.
Rectangle {
    id: cinema

    // Shown fades it in; Main.qml makes the window full screen around it.
    property bool shown: false
    // Texts Main.qml words, for the sleep timer and leveling buttons.
    property string sleepTip
    property string sleepLabel
    property string gainTip
    property string speedText
    property string speedTip
    property string loopTip
    signal closeRequested()

    property bool idle: false
    // 0 to 1 as the view opens; each part comes in over its own stretch.
    property real reveal: 0
    // 0 to 1 as a new track's name comes in.
    property real arrival: 1
    // The pointer across the screen, -1 to 1, which the cover leans toward.
    property real leanX: 0
    property real leanY: 0

    // Up Next, along the right, opened with U; the picture makes room.
    property bool queueOpen: false
    readonly property real panelWidth: Math.min(big(400), width * 0.4)
    // The width the cover and the name share.
    property real stageWidth: width - (queueOpen ? panelWidth : 0)
    Behavior on stageWidth { NumberAnimation { duration: 420; easing.type: Easing.OutCubic } }

    readonly property bool wide: stageWidth > height * 1.2
    readonly property real zoom: Math.max(1, Math.min(1.7, height / 900))
    readonly property real bars: Math.max(px(56), Math.round(height * 0.075))
    readonly property real margin: Math.round(stageWidth * (wide ? 0.07 : 0.08))
    // The picture between the bars.
    readonly property real pictureHeight: height - bars * 2
    readonly property real coverSize: wide ? Math.min(pictureHeight * 0.74, stageWidth * 0.36)
                                           : Math.max(px(120), Math.min(stageWidth - margin * 2, big(520),
                                                 pictureHeight * 0.88 - gap - credits.implicitHeight))
    // Between the cover and the name, one above the other.
    readonly property real gap: big(36)
    // The cover and the name together, centered in the picture.
    readonly property real stackTop: bars + Math.max(big(16), (pictureHeight - coverSize - gap - credits.implicitHeight) / 2)
    readonly property real textWidth: wide ? stageWidth - margin * 2 - coverSize - stageWidth * 0.06
                                           : Math.min(stageWidth - margin * 2, big(620))

    // A name in parts: "002 - Al-Baqarah (The Cow) سورة البقرة" is number
    // 002, Al-Baqarah (The Cow), and سورة البقرة; "Bader Alturki - القارئ
    // بدر التركي" is a name in two scripts. A name in one script is one part.
    function parts(text, numbered) {
        let rest = (text || "").trim()
        let number = ""
        if (numbered) {
            const found = rest.match(/^(\d{1,4})(?:\s*[-–—.:_)]\s*|\s+)(.+)$/)
            if (found) {
                number = found[1]
                rest = found[2]
            }
        }
        const rightToLeft = /[\u0590-\u08FF\uFB1D-\uFDFF\uFE70-\uFEFF]/
        const latin = /[A-Za-z\u00C0-\u024F]/
        const trim = s => s.replace(/^[\s\-–—|·:,/]+|[\s\-–—|·:,/]+$/g, "")
        const at = rest.search(rightToLeft)
        let first = rest, second = ""
        if (at > 0 && latin.test(rest.slice(0, at))) {
            first = trim(rest.slice(0, at))
            second = trim(rest.slice(at))
        } else if (at === 0) {
            const back = rest.search(latin)
            if (back > 0) {
                first = trim(rest.slice(0, back))
                second = trim(rest.slice(back))
            }
        }
        return { number: number, first: first, second: second }
    }
    readonly property var titleParts: parts(backend.currentPath !== "" ? backend.currentTitle : qsTr("Nothing playing"), true)
    readonly property var artistParts: parts(backend.currentArtist, false)
    readonly property var albumParts: parts(backend.currentAlbum, false)
    function joined(part) {
        return part.second !== "" ? part.first + "   ·   " + part.second : part.first
    }

    // The cover's most vivid color, made bright enough to read on the dark;
    // the theme's accent when there's no cover or it has no color.
    property color found: theme.accent
    // How light the cover is overall, 0 to 1: a pale one is dimmed more
    // behind the text.
    property real coverLightness: 0.4
    Behavior on coverLightness { NumberAnimation { duration: 900 } }
    readonly property color tint: Qt.hsla(found.hslHue, Math.max(0.45, Math.min(0.85, found.hslSaturation)),
                                          Math.max(0.6, Math.min(0.72, found.hslLightness)), 1)
    Behavior on found { ColorAnimation { duration: 900 } }

    readonly property color ink: "#f4f1ec"
    readonly property color dim: Qt.alpha(ink, 0.62)
    readonly property color faint: Qt.alpha(ink, 0.4)

    function px(n) {
        return Math.round(n * textSize.scale)
    }

    function big(n) {
        return Math.round(n * textSize.scale * zoom)
    }

    // Where v is from a to b, as 0 to 1.
    function stage(v, a, b) {
        return Math.max(0, Math.min(1, (v - a) / (b - a)))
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

    color: "black"
    opacity: shown ? 1 : 0
    visible: opacity > 0
    clip: true
    Behavior on opacity { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }

    onShownChanged: {
        if (shown) {
            reveal = 0
            opening.restart()
            wake()
        }
    }
    NumberAnimation {
        id: opening
        target: cinema
        property: "reveal"
        from: 0
        to: 1
        duration: 1300
        easing.type: Easing.OutCubic
    }
    NumberAnimation {
        id: arriving
        target: cinema
        property: "arrival"
        from: 0
        to: 1
        duration: 700
        easing.type: Easing.OutCubic
    }

    Timer {
        id: rest
        interval: 3000
        running: cinema.shown && backend.playing && !cinema.idle && !cinema.queueOpen
        onTriggered: cinema.idle = true
    }
    Connections {
        target: backend
        function onCurrentChanged() {
            cinema.wake()
            if (cinema.visible)
                arriving.restart()
        }
        function onPlayingChanged() { cinema.wake() }
    }

    // Any movement wakes the controls, and the cover leans after the
    // pointer; the pointer hides with the controls.
    HoverHandler {
        cursorShape: cinema.idle ? Qt.BlankCursor : Qt.ArrowCursor
        // Moving pictures send hover events of their own; only the pointer
        // really moving counts.
        property point last: Qt.point(-1, -1)
        onPointChanged: {
            const at = point.scenePosition
            if (Math.abs(at.x - last.x) < 2 && Math.abs(at.y - last.y) < 2)
                return
            last = at
            cinema.wake()
            if (cinema.width > 0 && cinema.height > 0) {
                cinema.leanX = point.position.x / cinema.width * 2 - 1
                cinema.leanY = point.position.y / cinema.height * 2 - 1
            }
        }
    }
    MouseArea {
        anchors.fill: parent
        onClicked: cinema.wake()
        onDoubleClicked: cinema.closeRequested()
    }

    // Reads the cover's colors from a small copy of it.
    Canvas {
        id: sampler
        width: 24
        height: 24
        opacity: 0.01
        z: -1
        property string source: backend.artUrl
        onSourceChanged: {
            if (source === "") {
                cinema.found = theme.accent
                cinema.coverLightness = 0.4
            }
            else if (isImageLoaded(source))
                requestPaint()
            else
                loadImage(source)
        }
        onImageLoaded: requestPaint()
        Component.onCompleted: if (source !== "") loadImage(source)
        onPaint: {
            if (source === "" || !isImageLoaded(source))
                return
            const context = getContext("2d")
            context.clearRect(0, 0, width, height)
            context.drawImage(source, 0, 0, width, height)
            const data = context.getImageData(0, 0, width, height).data
            // Hues add as directions, each weighed by how vivid it is, so
            // a white or gray cover gives no color of its own.
            let x = 0, y = 0, weight = 0, saturation = 0, lightness = 0, overall = 0
            for (let i = 0; i < data.length; i += 4) {
                const c = Qt.rgba(data[i] / 255, data[i + 1] / 255, data[i + 2] / 255, 1)
                const s = c.hslSaturation, l = c.hslLightness
                overall += l
                const w = s * s * Math.max(0, 1 - Math.abs(l - 0.5) * 2)
                if (c.hslHue < 0 || w <= 0)
                    continue
                const angle = c.hslHue * Math.PI * 2
                x += Math.cos(angle) * w
                y += Math.sin(angle) * w
                weight += w
                saturation += s * w
                lightness += l * w
            }
            cinema.coverLightness = overall / (data.length / 4)
            if (weight < data.length / 4 * 0.02) {
                cinema.found = theme.accent
                return
            }
            let hue = Math.atan2(y, x) / (Math.PI * 2)
            if (hue < 0)
                hue += 1
            cinema.found = Qt.hsla(hue, saturation / weight, lightness / weight, 1)
        }
    }

    // The cover, spread across the screen, dark and soft, drifting slowly;
    // a new cover fades in over the last one.
    Item {
        id: backdrop
        anchors.fill: parent
        opacity: cinema.stage(cinema.reveal, 0, 0.6)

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
            sourceSize: Qt.size(40, 40)
            visible: false
        }
        Image {
            id: secondArt
            anchors.fill: drift
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            sourceSize: Qt.size(40, 40)
            visible: false
        }

        Item {
            id: drift
            x: (parent.width - width) / 2 - cinema.leanX * parent.width * 0.012
            y: (parent.height - height) / 2 - cinema.leanY * parent.height * 0.012
            width: parent.width * 1.2
            height: parent.height * 1.2
            Behavior on x { SmoothedAnimation { velocity: 60 } }
            Behavior on y { SmoothedAnimation { velocity: 60 } }

            SequentialAnimation on scale {
                running: cinema.visible && backend.playing
                loops: Animation.Infinite
                NumberAnimation { from: 1; to: 1.12; duration: 28000; easing.type: Easing.InOutSine }
                NumberAnimation { from: 1.12; to: 1; duration: 28000; easing.type: Easing.InOutSine }
            }

            MultiEffect {
                anchors.fill: parent
                source: firstArt
                autoPaddingEnabled: false
                blurEnabled: true
                blur: 1
                blurMax: 64
                blurMultiplier: 1
                saturation: 0.15
                brightness: -0.18
                opacity: backdrop.first && firstArt.status === Image.Ready && firstArt.source != "" ? 0.85 : 0
                Behavior on opacity { NumberAnimation { duration: 1200; easing.type: Easing.InOutQuad } }
            }
            MultiEffect {
                anchors.fill: parent
                source: secondArt
                autoPaddingEnabled: false
                blurEnabled: true
                blur: 1
                blurMax: 64
                blurMultiplier: 1
                saturation: 0.15
                brightness: -0.18
                opacity: !backdrop.first && secondArt.status === Image.Ready && secondArt.source != "" ? 0.85 : 0
                Behavior on opacity { NumberAnimation { duration: 1200; easing.type: Easing.InOutQuad } }
            }
        }

        // Two slow lights in the cover's color, which keep the picture
        // alive with no cover at all.
        Repeater {
            model: 2
            delegate: Item {
                id: light
                required property int index
                readonly property real size: Math.max(cinema.width, cinema.height) * (index === 0 ? 0.62 : 0.5)
                width: size
                height: size
                x: (index === 0 ? cinema.width * 0.62 : -cinema.width * 0.05) + driftX
                y: (index === 0 ? -cinema.height * 0.2 : cinema.height * 0.45) + driftY
                property real driftX: 0
                property real driftY: 0
                opacity: (cinema.wide || index === 0 ? 0.32 : 0.22) * glow
                property real glow: 1

                SequentialAnimation on driftX {
                    running: cinema.visible && backend.playing
                    loops: Animation.Infinite
                    NumberAnimation { to: cinema.width * (light.index === 0 ? -0.08 : 0.1); duration: 19000 + light.index * 7000; easing.type: Easing.InOutSine }
                    NumberAnimation { to: 0; duration: 19000 + light.index * 7000; easing.type: Easing.InOutSine }
                }
                SequentialAnimation on driftY {
                    running: cinema.visible && backend.playing
                    loops: Animation.Infinite
                    NumberAnimation { to: cinema.height * (light.index === 0 ? 0.12 : -0.1); duration: 23000 + light.index * 5000; easing.type: Easing.InOutSine }
                    NumberAnimation { to: 0; duration: 23000 + light.index * 5000; easing.type: Easing.InOutSine }
                }
                SequentialAnimation on glow {
                    running: cinema.visible && backend.playing
                    loops: Animation.Infinite
                    NumberAnimation { to: 0.7; duration: 5200 + light.index * 1300; easing.type: Easing.InOutSine }
                    NumberAnimation { to: 1; duration: 5200 + light.index * 1300; easing.type: Easing.InOutSine }
                }

                Rectangle {
                    id: orb
                    anchors.fill: parent
                    radius: width / 2
                    color: cinema.tint
                    visible: false
                }
                MultiEffect {
                    anchors.fill: parent
                    source: orb
                    autoPaddingEnabled: true
                    blurEnabled: true
                    blur: 1
                    blurMax: 64
                    blurMultiplier: 4
                }
            }
        }

        // Pale covers dim further, so the text always reads.
        Rectangle {
            anchors.fill: parent
            color: "black"
            opacity: Math.max(0, cinema.coverLightness - 0.35) * 1.1
        }

        // Darker toward the edges, like a lens.
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeWidth: -1
                fillGradient: RadialGradient {
                    centerX: cinema.width / 2
                    centerY: cinema.height * 0.48
                    centerRadius: Math.max(cinema.width, cinema.height) * 0.75
                    focalX: centerX
                    focalY: centerY
                    GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, 0.18) }
                    GradientStop { position: 0.55; color: Qt.rgba(0, 0, 0, 0.42) }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.88) }
                }
                startX: 0; startY: 0
                PathLine { x: cinema.width; y: 0 }
                PathLine { x: cinema.width; y: cinema.height }
                PathLine { x: 0; y: cinema.height }
                PathLine { x: 0; y: 0 }
            }
        }
        // Grain, as on film.
        Image {
            anchors.fill: parent
            source: "qrc:/grain.png"
            fillMode: Image.Tile
            opacity: 0.045
            smooth: false
        }
    }

    // The cover, large and floating, leaning a little after the pointer,
    // lit from behind in its own colors. It settles back while paused.
    Item {
        id: coverBox
        width: cinema.coverSize
        height: cinema.coverSize
        x: cinema.wide ? cinema.stageWidth - cinema.margin - width : (cinema.stageWidth - width) / 2
        y: cinema.wide ? cinema.bars + (cinema.pictureHeight - height) / 2 : cinema.stackTop
        opacity: cinema.stage(cinema.reveal, 0.15, 0.6)
        antialiasing: true
        scale: (backend.playing ? 1 : 0.94) * (0.9 + 0.1 * cinema.stage(cinema.reveal, 0.15, 0.8))
        Behavior on scale { NumberAnimation { duration: 600; easing.type: Easing.OutBack; easing.overshoot: 1.1 } }

        transform: Rotation {
            origin.x: coverBox.width / 2
            origin.y: coverBox.height / 2
            axis { x: 0; y: 1; z: 0 }
            angle: (cinema.wide ? -7 : 0) + cinema.leanX * 5
            Behavior on angle { SmoothedAnimation { velocity: 8 } }
        }

        MultiEffect {
            anchors.centerIn: parent
            width: parent.width * 0.9
            height: parent.height * 0.9
            source: glowArt
            autoPaddingEnabled: true
            blurEnabled: true
            blur: 1.0
            blurMax: 64
            blurMultiplier: 3
            saturation: 0.7
            brightness: 0.12
            opacity: glowArt.status === Image.Ready && backend.artUrl !== "" ? 0.85 : 0
            Behavior on opacity { NumberAnimation { duration: 700 } }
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
        // With no cover, a light in the theme's color takes the glow's place.
        Rectangle {
            id: plainGlow
            anchors.fill: parent
            radius: width / 2
            color: cinema.tint
            visible: false
        }
        MultiEffect {
            anchors.centerIn: parent
            width: parent.width * 0.8
            height: parent.height * 0.8
            source: plainGlow
            autoPaddingEnabled: true
            blurEnabled: true
            blur: 1
            blurMax: 64
            blurMultiplier: 3
            opacity: backend.artUrl === "" ? 0.45 : 0
        }

        Item {
            id: art
            anchors.fill: parent

            layer.enabled: true
            layer.smooth: true
            layer.effect: MultiEffect {
                shadowEnabled: true
                shadowColor: "black"
                shadowBlur: 1.0
                shadowOpacity: 0.7
                shadowVerticalOffset: cinema.big(26)
                shadowScale: 0.98
            }

            CoverArt {
                objectName: "cinemaArt"
                anchors.fill: parent
                source: backend.artUrl
                radius: theme.radius > 0 ? Math.max(theme.radius, 12) : 0
            }
            // A sheen across the top, as on glass.
            Rectangle {
                anchors.fill: parent
                radius: theme.radius > 0 ? Math.max(theme.radius, 12) : 0
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.12) }
                    GradientStop { position: 0.35; color: Qt.rgba(1, 1, 1, 0) }
                }
                border.color: Qt.rgba(1, 1, 1, 0.1)
                border.width: 1
            }
        }
    }

    // The name, set large: what's playing, the track, who and where from,
    // then the progress and the controls.
    ColumnLayout {
        id: credits
        width: cinema.textWidth
        x: cinema.wide ? cinema.margin : (cinema.stageWidth - width) / 2
        y: cinema.wide ? cinema.bars + (cinema.pictureHeight - height) / 2
                       : cinema.stackTop + cinema.coverSize + cinema.gap
        spacing: 0

        readonly property int align: cinema.wide ? Text.AlignLeft : Text.AlignHCenter

        // Each line rises into place in turn as the view opens, and the
        // name again when the track changes.
        component Rise: Item {
            property real from: 0
            property bool arrives: false
            readonly property real progress: cinema.stage(cinema.reveal, from, from + 0.5)
                                             * (arrives ? cinema.arrival : 1)
            opacity: progress
            transform: Translate { y: (1 - progress) * cinema.big(26) }
        }

        Rise {
            from: 0.3
            Layout.fillWidth: true
            implicitHeight: eyebrow.implicitHeight

            RowLayout {
                id: eyebrow
                width: Math.min(implicitWidth, parent.width)
                x: cinema.wide ? 0 : (parent.width - width) / 2
                spacing: cinema.big(10)

                // The track's number, taken off the front of its name.
                Rectangle {
                    visible: cinema.titleParts.number !== ""
                    Layout.preferredWidth: number.implicitWidth + cinema.big(12)
                    Layout.preferredHeight: number.implicitHeight + cinema.big(4)
                    Layout.rightMargin: cinema.big(4)
                    radius: Math.min(height / 2, theme.radius > 0 ? 6 : 0)
                    color: "transparent"
                    border.color: Qt.alpha(cinema.tint, 0.7)
                    Label {
                        id: number
                        objectName: "cinemaNumber"
                        anchors.centerIn: parent
                        text: cinema.titleParts.number
                        color: cinema.tint
                        font.pixelSize: cinema.big(12)
                        font.weight: Font.DemiBold
                        font.letterSpacing: cinema.big(1)
                        font.features: { "tnum": 1 }
                    }
                }
                PlayingBars {
                    Layout.preferredWidth: 15
                    Layout.preferredHeight: 12
                    running: backend.playing && cinema.visible
                    color: cinema.tint
                }
                Label {
                    Layout.fillWidth: true
                    text: (backend.playing ? qsTr("Now playing") : qsTr("Paused"))
                          + (backend.queueSize > 1 ? "   ·   " + qsTr("%1 of %2").arg(cinema.count(backend.queuePosition + 1))
                                                                                .arg(cinema.count(backend.queueSize))
                                                   : "")
                    color: cinema.tint
                    font.pixelSize: cinema.big(12)
                    font.weight: Font.DemiBold
                    font.letterSpacing: cinema.big(3)
                    font.capitalization: Font.AllUppercase
                    elide: Text.ElideRight
                }
            }
        }

        Rise {
            from: 0.38
            arrives: true
            Layout.fillWidth: true
            Layout.topMargin: cinema.big(18)
            implicitHeight: title.implicitHeight + (subtitle.visible ? subtitle.implicitHeight + cinema.big(8) : 0)

            Label {
                id: title
                objectName: "cinemaTitle"
                width: parent.width
                horizontalAlignment: credits.align
                text: cinema.titleParts.first
                color: cinema.ink
                // Long names step down a size rather than run to three lines.
                readonly property int size: cinema.big(cinema.wide ? (text.length > 34 ? 56 : 76) : (text.length > 28 ? 40 : 54))
                font.pixelSize: size
                font.weight: Font.Bold
                font.letterSpacing: -size * 0.025
                lineHeight: 1.02
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            // The name in its other script, on a line of its own.
            Label {
                id: subtitle
                objectName: "cinemaSubtitle"
                y: title.height + cinema.big(8)
                width: parent.width
                visible: text !== ""
                horizontalAlignment: credits.align
                text: cinema.titleParts.second
                color: Qt.alpha(cinema.ink, 0.86)
                font.pixelSize: Math.round(title.size * 0.6)
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
        }

        Rise {
            from: 0.46
            arrives: true
            Layout.fillWidth: true
            Layout.topMargin: cinema.big(18)
            implicitHeight: byline.implicitHeight
            visible: byline.text !== ""

            Label {
                id: byline
                width: parent.width
                horizontalAlignment: credits.align
                text: cinema.joined(cinema.artistParts)
                color: Qt.alpha(cinema.ink, 0.9)
                font.pixelSize: cinema.big(24)
                font.weight: Font.Medium
                elide: Text.ElideRight
            }
        }
        Rise {
            from: 0.5
            arrives: true
            Layout.fillWidth: true
            Layout.topMargin: cinema.big(6)
            implicitHeight: album.implicitHeight
            visible: album.text !== ""

            Label {
                id: album
                width: parent.width
                horizontalAlignment: credits.align
                text: cinema.joined(cinema.albumParts)
                color: cinema.dim
                font.pixelSize: cinema.big(17)
                elide: Text.ElideRight
            }
        }

        // The progress and the controls. Timelines and playback controls
        // read left to right in every language.
        Rise {
            from: 0.56
            Layout.fillWidth: true
            Layout.topMargin: cinema.big(44)
            implicitHeight: controls.implicitHeight
            LayoutMirroring.enabled: false
            LayoutMirroring.childrenInherit: true

            ColumnLayout {
                id: controls
                width: parent.width
                spacing: 0
                opacity: cinema.idle ? 0 : 1
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: 500 } }

                Slider {
                    id: seek
                    objectName: "cinemaSeek"
                    Layout.fillWidth: true
                    focusPolicy: Qt.NoFocus
                    hoverEnabled: true
                    padding: 0
                    implicitHeight: cinema.big(22)
                    from: 0
                    to: Math.max(1, backend.duration)
                    value: backend.position
                    enabled: backend.duration > 0
                    onMoved: backend.seek(value)
                    readonly property bool active: enabled && (hovered || pressed)

                    background: Item {
                        y: (seek.height - height) / 2
                        width: seek.width
                        height: seek.active ? 6 : 4
                        Behavior on height { NumberAnimation { duration: 140 } }
                        Rectangle {
                            anchors.fill: parent
                            radius: height / 2
                            color: Qt.alpha(cinema.ink, 0.18)
                        }
                        Rectangle {
                            width: seek.visualPosition * parent.width
                            height: parent.height
                            radius: height / 2
                            color: cinema.tint
                        }
                        // A passage repeating, with a tick at each end.
                        Rectangle {
                            visible: backend.loopStart >= 0 && backend.loopEnd >= 0
                            x: backend.loopStart / seek.to * parent.width
                            width: Math.max(2, (backend.loopEnd - backend.loopStart) / seek.to * parent.width)
                            height: parent.height
                            radius: height / 2
                            color: Qt.alpha(cinema.ink, 0.45)
                        }
                        Repeater {
                            model: [backend.loopStart, backend.loopEnd]
                            delegate: Rectangle {
                                required property real modelData
                                visible: modelData >= 0
                                x: modelData / seek.to * parent.width - 1
                                anchors.verticalCenter: parent.verticalCenter
                                width: 2
                                height: cinema.big(14)
                                radius: 1
                                color: cinema.ink
                            }
                        }
                    }
                    handle: Rectangle {
                        x: seek.visualPosition * seek.width - width / 2
                        y: (seek.height - height) / 2
                        width: cinema.big(14)
                        height: width
                        radius: width / 2
                        color: cinema.ink
                        opacity: seek.active ? 1 : 0
                        scale: seek.pressed ? 1.2 : 1
                        Behavior on opacity { NumberAnimation { duration: 140 } }
                        Behavior on scale { NumberAnimation { duration: 100 } }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: cinema.big(6)
                    Label {
                        Layout.fillWidth: true
                        text: cinema.clock(backend.position)
                        color: cinema.dim
                        font.pixelSize: cinema.big(13)
                        font.features: { "tnum": 1 }
                    }
                    Label {
                        text: backend.duration > 0 ? "−" + cinema.clock(backend.duration - backend.position) : ""
                        color: cinema.dim
                        font.pixelSize: cinema.big(13)
                        font.features: { "tnum": 1 }
                    }
                }

                RowLayout {
                    Layout.topMargin: cinema.big(22)
                    Layout.alignment: cinema.wide ? Qt.AlignLeft : Qt.AlignHCenter
                    spacing: cinema.big(14)

                    // The play button, filled with the cover's color.
                    AbstractButton {
                        id: play
                        objectName: "cinemaPlay"
                        Layout.preferredWidth: cinema.big(74)
                        Layout.preferredHeight: cinema.big(74)
                        focusPolicy: Qt.NoFocus
                        hoverEnabled: true
                        scale: pressed ? 0.93 : hovered ? 1.06 : 1
                        Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutQuad } }
                        onClicked: backend.togglePlay()
                        ToolTip.visible: hovered
                        ToolTip.delay: 600
                        ToolTip.text: qsTr("Play or pause (Space)")

                        background: Rectangle {
                            radius: width / 2
                            color: cinema.tint
                            layer.enabled: true
                            layer.effect: MultiEffect {
                                shadowEnabled: true
                                shadowColor: cinema.tint
                                shadowBlur: 1
                                shadowOpacity: play.hovered ? 0.75 : 0.45
                                shadowVerticalOffset: 0
                            }
                        }
                        contentItem: Item {
                            Glyph {
                                anchors.centerIn: parent
                                glyph: backend.playing ? "pause" : "play"
                                size: cinema.big(30)
                                color: Qt.hsla(cinema.tint.hslHue, 0.35, 0.1, 1)
                            }
                        }
                    }

                    component Control: IconButton {
                        icon.color: hovered ? cinema.ink : Qt.alpha(cinema.ink, 0.82)
                        Material.foreground: cinema.ink
                    }

                    Control {
                        glyph: "previous"
                        size: cinema.big(30)
                        tip: qsTr("Previous (P)")
                        onClicked: backend.previous()
                    }
                    Control {
                        glyph: "next"
                        size: cinema.big(30)
                        tip: qsTr("Next (N)")
                        onClicked: backend.next()
                    }
                    Rectangle {
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: cinema.big(26)
                        Layout.leftMargin: cinema.big(6)
                        Layout.rightMargin: cinema.big(6)
                        color: Qt.alpha(cinema.ink, 0.2)
                    }
                    Control {
                        glyph: "shuffle"
                        size: cinema.big(21)
                        icon.color: backend.shuffle ? cinema.tint : cinema.faint
                        tip: qsTr("Shuffle (S)")
                        onClicked: backend.shuffle = !backend.shuffle
                    }
                    Control {
                        glyph: backend.repeat === 2 ? "repeat-one" : "repeat"
                        size: cinema.big(21)
                        icon.color: backend.repeat !== 0 ? cinema.tint : cinema.faint
                        tip: backend.repeat === 2 ? qsTr("Repeating this track (R; Shift+R for how many)")
                           : backend.repeat === 1 ? qsTr("Repeating the library (R)")
                           : qsTr("Repeat (R)")
                        onClicked: backend.cycleRepeat()
                    }
                }
            }
        }
    }

    // Up Next, along the right between the bars: the queue from the
    // playing track on; a click plays one.
    Rectangle {
        id: panel
        objectName: "cinemaQueue"
        x: cinema.width - (cinema.queueOpen ? width : 0)
        y: cinema.bars
        width: cinema.panelWidth
        height: cinema.pictureHeight
        visible: x < cinema.width
        color: Qt.rgba(0, 0, 0, 0.55)
        Behavior on x { NumberAnimation { duration: 420; easing.type: Easing.OutCubic } }

        Rectangle {
            width: 1
            height: parent.height
            color: Qt.alpha(cinema.ink, 0.1)
        }
        // Clicks and the wheel stay in the panel.
        MouseArea {
            anchors.fill: parent
            onWheel: wheel => wheel.accepted = false
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: cinema.px(18)
            anchors.leftMargin: cinema.px(22)
            spacing: cinema.px(10)

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: qsTr("Up Next")
                    color: cinema.ink
                    font.pixelSize: cinema.px(18)
                    font.weight: Font.Bold
                }
                Label {
                    text: backend.upNext.count > 1 ? cinema.count(backend.upNext.count - 1) : ""
                    color: cinema.dim
                    font.pixelSize: cinema.px(13)
                }
                Chrome {
                    glyph: "close"
                    size: 16
                    tip: qsTr("Close Up Next (U)")
                    onClicked: cinema.queueOpen = false
                }
            }

            ListView {
                id: upcoming
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: cinema.queueOpen || panel.visible ? backend.upNext : null
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                delegate: Item {
                    id: row
                    required property int index
                    required property string title
                    required property string subtitle
                    required property real duration
                    required property bool current
                    width: ListView.view.width
                    height: cinema.px(50)

                    Rectangle {
                        anchors.fill: parent
                        radius: Math.min(theme.radius, 8)
                        color: row.current ? Qt.alpha(cinema.tint, 0.18)
                             : rowHover.containsMouse ? Qt.alpha(cinema.ink, 0.07) : "transparent"
                    }
                    MouseArea {
                        id: rowHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: row.current ? Qt.ArrowCursor : Qt.PointingHandCursor
                        onClicked: if (!row.current) backend.playFromQueue(row.index)
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: cinema.px(10)
                        anchors.rightMargin: cinema.px(10)
                        spacing: cinema.px(10)

                        Item {
                            Layout.preferredWidth: cinema.px(22)
                            Layout.preferredHeight: cinema.px(14)
                            PlayingBars {
                                anchors.centerIn: parent
                                visible: row.current
                                running: row.current && backend.playing
                                color: cinema.tint
                            }
                            Label {
                                anchors.centerIn: parent
                                visible: !row.current
                                text: cinema.count(row.index)
                                color: cinema.faint
                                font.pixelSize: cinema.px(12)
                                font.features: { "tnum": 1 }
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                text: row.title
                                color: row.current ? cinema.tint : cinema.ink
                                font.pixelSize: cinema.px(14)
                                font.weight: row.current ? Font.DemiBold : Font.Normal
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                visible: text !== ""
                                text: row.subtitle
                                color: cinema.dim
                                font.pixelSize: cinema.px(12)
                                elide: Text.ElideRight
                            }
                        }
                        Label {
                            text: row.duration > 0 ? cinema.clock(row.duration) : ""
                            color: cinema.dim
                            font.pixelSize: cinema.px(12)
                            font.features: { "tnum": 1 }
                        }
                    }
                }
            }
        }
    }

    // The black bars, which close in as the view opens.
    Rectangle {
        id: topBar
        anchors.left: parent.left
        anchors.right: parent.right
        y: -height * (1 - cinema.stage(cinema.reveal, 0, 0.45))
        height: cinema.bars
        color: "black"
    }
    Rectangle {
        id: bottomBar
        anchors.left: parent.left
        anchors.right: parent.right
        y: cinema.height - height * cinema.stage(cinema.reveal, 0, 0.45)
        height: cinema.bars
        color: "black"
    }

    // While the controls are away, a hairline of progress along the
    // bottom bar's edge.
    Rectangle {
        anchors.left: parent.left
        anchors.bottom: bottomBar.top
        height: 2
        width: parent.width * (backend.duration > 0 ? backend.position / backend.duration : 0)
        color: cinema.tint
        opacity: cinema.idle ? 0.9 : 0
        Behavior on opacity { NumberAnimation { duration: 600 } }
    }

    component Chrome: IconButton {
        icon.color: hovered ? cinema.ink : cinema.dim
        Material.foreground: cinema.ink
    }

    // In the top bar: the time and the library; the sleep timer, leveling,
    // and the way back to the window.
    RowLayout {
        anchors.verticalCenter: topBar.verticalCenter
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: cinema.margin / 2
        anchors.rightMargin: cinema.margin / 2
        spacing: 4
        opacity: cinema.idle ? 0 : cinema.stage(cinema.reveal, 0.45, 0.9)
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 500 } }

        Label {
            id: now
            property date time: new Date()
            text: Qt.locale().toString(time, Qt.locale().timeFormat(Locale.ShortFormat))
            color: cinema.ink
            font.pixelSize: cinema.px(14)
            font.weight: Font.DemiBold
            font.features: { "tnum": 1 }
            Timer {
                interval: 5000
                running: cinema.visible
                repeat: true
                triggeredOnStart: true
                onTriggered: now.time = new Date()
            }
        }
        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: cinema.px(14)
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            color: Qt.alpha(cinema.ink, 0.25)
        }
        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignLeft
            text: backend.libraryName
            color: cinema.dim
            font.pixelSize: cinema.px(13)
            elide: Text.ElideRight
        }
        Label {
            visible: backend.sleepMinutes !== 0
            text: cinema.sleepLabel
            color: cinema.tint
            font.pixelSize: cinema.px(12)
            font.bold: true
        }
        Chrome {
            glyph: "sleep"
            size: 18
            icon.color: backend.sleepMinutes !== 0 ? cinema.tint : hovered ? cinema.ink : cinema.dim
            tip: cinema.sleepTip
            onClicked: backend.cycleSleep()
        }
        Chrome {
            glyph: "gain"
            size: 18
            icon.color: backend.replayGain !== 0 ? cinema.tint : hovered ? cinema.ink : cinema.dim
            tip: cinema.gainTip
            onClicked: backend.cycleReplayGain()
        }
        ToolButton {
            focusPolicy: Qt.NoFocus
            text: cinema.speedText
            font.pixelSize: cinema.px(12)
            font.bold: backend.speed !== 1
            font.features: { "tnum": 1 }
            Material.foreground: backend.speed !== 1 ? cinema.tint : hovered ? cinema.ink : cinema.dim
            Material.roundedScale: theme.radius
            ToolTip.visible: hovered
            ToolTip.delay: 600
            ToolTip.text: cinema.speedTip
            onClicked: backend.cycleSpeed()
        }
        Chrome {
            glyph: "loop"
            size: 18
            icon.color: backend.loopStart >= 0 ? cinema.tint : hovered ? cinema.ink : cinema.dim
            tip: cinema.loopTip
            onClicked: backend.markLoop()
        }
        Chrome {
            objectName: "cinemaQueueButton"
            glyph: "queue"
            size: 19
            icon.color: cinema.queueOpen ? cinema.tint : hovered ? cinema.ink : cinema.dim
            tip: qsTr("Up Next (U)")
            onClicked: cinema.queueOpen = !cinema.queueOpen
        }
        Chrome {
            objectName: "cinemaClose"
            Layout.leftMargin: 6
            glyph: "fullscreen-exit"
            size: 20
            tip: qsTr("Leave full screen (Esc)")
            onClicked: cinema.closeRequested()
        }
    }

    // In the bottom bar: what plays next, and the volume.
    RowLayout {
        anchors.verticalCenter: bottomBar.verticalCenter
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: cinema.margin / 2
        anchors.rightMargin: cinema.margin / 2
        spacing: 10
        opacity: cinema.idle ? 0 : cinema.stage(cinema.reveal, 0.45, 0.9)
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 500 } }

        // Row 1 of the queue is the next track. Row 0 takes no room, so
        // the view makes only the row it shows.
        ListView {
            objectName: "cinemaNext"
            Layout.fillWidth: true
            Layout.preferredHeight: cinema.px(22)
            interactive: false
            cacheBuffer: 0
            clip: true
            model: backend.upNext
            visible: backend.upNext.count > 1
            delegate: RowLayout {
                required property int index
                required property string title
                required property string subtitle
                width: ListView.view.width
                height: index === 1 ? cinema.px(22) : 0
                visible: index === 1
                spacing: 10

                Label {
                    text: qsTr("Next")
                    color: cinema.tint
                    font.pixelSize: cinema.px(11)
                    font.bold: true
                    font.letterSpacing: 2
                    font.capitalization: Font.AllUppercase
                }
                Label {
                    Layout.fillWidth: true
                    Layout.maximumWidth: cinema.width * 0.5
                    horizontalAlignment: Text.AlignLeft
                    text: subtitle !== "" ? title + "  ·  " + subtitle : title
                    color: cinema.dim
                    font.pixelSize: cinema.px(13)
                    elide: Text.ElideRight
                }
            }
        }
        Item {
            Layout.fillWidth: true
            visible: backend.upNext.count <= 1
        }
        Chrome {
            glyph: backend.muted || backend.volume === 0 ? "mute" : "volume"
            size: 18
            tip: qsTr("Mute (M)")
            onClicked: backend.muted = !backend.muted
        }
        Slider {
            id: volume
            Layout.preferredWidth: cinema.px(130)
            focusPolicy: Qt.NoFocus
            hoverEnabled: true
            padding: 0
            implicitHeight: 20
            from: 0
            to: 1
            value: backend.muted ? 0 : backend.volume
            onMoved: backend.volume = value
            background: Item {
                y: (volume.height - height) / 2
                width: volume.width
                height: 3
                Rectangle {
                    anchors.fill: parent
                    radius: height / 2
                    color: Qt.alpha(cinema.ink, 0.2)
                }
                Rectangle {
                    width: volume.visualPosition * parent.width
                    height: parent.height
                    radius: height / 2
                    color: volume.hovered || volume.pressed ? cinema.tint : cinema.dim
                }
            }
            handle: Rectangle {
                x: volume.visualPosition * volume.width - width / 2
                y: (volume.height - height) / 2
                width: 12
                height: 12
                radius: 6
                color: cinema.ink
                opacity: volume.hovered || volume.pressed ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 140 } }
            }
        }
    }
}
