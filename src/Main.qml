import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Effects
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1180
    height: 760
    minimumWidth: 820
    minimumHeight: 520
    visible: true
    title: backend.currentPath !== "" ? backend.currentTitle + " — Crate" : "Crate"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property color secondary: theme.colors.dark_foreground || Qt.alpha(theme.foreground, 0.6)
    readonly property color divider: Qt.alpha(theme.foreground, 0.08)
    readonly property color selection: theme.colors.selection || Qt.alpha(theme.accent, 0.2)
    readonly property color sidebar: theme.colors.dark_background || theme.background
    readonly property color hover: Qt.alpha(theme.foreground, 0.05)
    readonly property int small: Math.min(4, theme.radius)

    // Which side the keyboard moves through: 0 the libraries, 1 the tracks.
    property int pane: 1
    // The track the keyboard is on, which isn't always the one playing.
    property int trackRow: 0
    property bool searching: false
    // Single-key shortcuts are off while the search field has the keyboard.
    readonly property bool typing: searchField.activeFocus
    readonly property int trackHeight: 52
    readonly property int libraryHeight: 36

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

    // A library's length: "47 min", or "2 hr 5 min".
    function span(ms) {
        void translator.language
        const minutes = Math.round(ms / 60000)
        const hours = Math.floor(minutes / 60)
        return hours > 0 ? qsTr("%1 hr %2 min").arg(count(hours)).arg(count(minutes % 60))
                         : qsTr("%1 min").arg(count(Math.max(1, minutes)))
    }

    function count(n) {
        void translator.language
        return n.toLocaleString(Qt.locale(), 'f', 0)
    }

    function problemText() {
        switch (backend.problem) {
        case "missing-library": return qsTr("The folder %1 doesn't exist any more.").arg(backend.problemDetail)
        case "unreadable-library": return qsTr("Can't read the folder %1.").arg(backend.problemDetail)
        case "play-failed": return qsTr("Can't play %1").arg(backend.problemDetail)
        case "picker-failed": return qsTr("Can't open the folder picker: %1").arg(backend.problemDetail)
        case "ffprobe-missing": return qsTr("Can't show how long tracks are: ffprobe, part of ffmpeg, isn't installed.")
        }
        return ""
    }

    function move(by) {
        if (pane === 0) {
            backend.selectLibrary(Math.max(0, Math.min(backend.libraries.count - 1, backend.selectedLibrary + by)))
        } else if (backend.tracks.count > 0) {
            trackRow = Math.max(0, Math.min(backend.tracks.count - 1, trackRow + by))
        }
    }

    function page() {
        return Math.max(1, Math.floor((pane === 0 ? libraryList.height / libraryHeight : trackList.height / trackHeight)) - 1)
    }

    function left() {
        const row = backend.selectedLibrary
        if (backend.libraries.isExpanded(row) && backend.libraries.hasChildrenAt(row))
            backend.collapseLibrary(row)
        else if (backend.libraries.parentRow(row) >= 0)
            backend.selectLibrary(backend.libraries.parentRow(row))
    }

    function right() {
        const row = backend.selectedLibrary
        if (!backend.libraries.hasChildrenAt(row))
            return
        if (!backend.libraries.isExpanded(row))
            backend.expandLibrary(row)
        else
            backend.selectLibrary(row + 1)
    }

    function activate() {
        if (pane === 0) {
            // The whole library, from its first track.
            pane = 1
            trackRow = 0
            backend.playTrack(0)
        } else {
            backend.playTrack(trackRow)
        }
    }

    function openSearch() {
        searching = true
        pane = 1
        searchField.forceActiveFocus()
    }

    function closeSearch() {
        backend.filter = ""
        searching = false
        win.contentItem.forceActiveFocus()
    }

    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !win.typing; onActivated: Qt.quit() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; enabled: !win.typing; onActivated: backend.togglePlay() }
    Shortcut { sequence: "Return"; enabled: !win.typing; onActivated: win.activate() }
    Shortcut { sequence: "Enter"; enabled: !win.typing; onActivated: win.activate() }
    Shortcut { sequence: "Tab"; enabled: !win.typing; onActivated: win.pane = 1 - win.pane }
    Shortcut { sequence: "Backtab"; enabled: !win.typing; onActivated: win.pane = 1 - win.pane }
    Shortcut { sequence: "Up"; enabled: !win.typing; onActivated: win.move(-1) }
    Shortcut { sequence: "Down"; enabled: !win.typing; onActivated: win.move(1) }
    Shortcut { sequence: "PgUp"; enabled: !win.typing; onActivated: win.move(-win.page()) }
    Shortcut { sequence: "PgDown"; enabled: !win.typing; onActivated: win.move(win.page()) }
    Shortcut { sequence: "Home"; enabled: !win.typing; onActivated: win.move(-1000000) }
    Shortcut { sequence: "End"; enabled: !win.typing; onActivated: win.move(1000000) }
    // Left and Right fold the library tree while it has the keyboard, which
    // mirrors in a right-to-left language, and seek otherwise, along the
    // timeline, which doesn't.
    Shortcut {
        sequence: "Left"; enabled: !win.typing
        onActivated: win.pane === 0 ? (win.rightToLeft ? win.right() : win.left()) : backend.seekBy(-5000)
    }
    Shortcut {
        sequence: "Right"; enabled: !win.typing
        onActivated: win.pane === 0 ? (win.rightToLeft ? win.left() : win.right()) : backend.seekBy(5000)
    }
    Shortcut { sequence: "Shift+Left"; enabled: !win.typing; onActivated: backend.seekBy(-30000) }
    Shortcut { sequence: "Shift+Right"; enabled: !win.typing; onActivated: backend.seekBy(30000) }
    Shortcut { sequence: "N"; enabled: !win.typing; onActivated: backend.next() }
    Shortcut { sequence: "P"; enabled: !win.typing; onActivated: backend.previous() }
    Shortcut { sequence: "S"; enabled: !win.typing; onActivated: backend.shuffle = !backend.shuffle }
    Shortcut { sequence: "R"; enabled: !win.typing; onActivated: backend.cycleRepeat() }
    Shortcut { sequences: ["+", "="]; enabled: !win.typing; onActivated: backend.changeVolume(0.05) }
    Shortcut { sequence: "-"; enabled: !win.typing; onActivated: backend.changeVolume(-0.05) }
    Shortcut { sequence: "M"; enabled: !win.typing; onActivated: backend.muted = !backend.muted }
    Shortcut { sequence: "O"; enabled: !win.typing; onActivated: backend.chooseLibrary() }
    Shortcut { sequence: "F5"; onActivated: backend.rescan() }
    Shortcut { sequence: "/"; enabled: !win.typing; onActivated: win.openSearch() }
    Shortcut { sequences: [StandardKey.Find]; onActivated: win.openSearch() }
    Shortcut {
        sequence: "Escape"; enabled: !win.typing
        onActivated: backend.filter !== "" ? win.closeSearch() : backend.clearProblem()
    }

    // The cursor lands on the playing track when a library shows it, and on
    // the first track otherwise.
    Connections {
        target: backend.tracks
        function onModelReset() {
            const playing = backend.tracks.rowOfPath(backend.currentPath)
            win.trackRow = playing >= 0 && backend.filter === "" ? playing : 0
            trackList.positionViewAtIndex(win.trackRow, ListView.Contain)
        }
    }
    Connections {
        target: backend
        function onSelectedLibraryChanged() { libraryList.positionViewAtIndex(backend.selectedLibrary, ListView.Contain) }
    }
    onTrackRowChanged: trackList.positionViewAtIndex(trackRow, ListView.Contain)

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // The library tree.
                Rectangle {
                    Layout.preferredWidth: 292
                    Layout.fillHeight: true
                    color: win.sidebar

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.topMargin: 14
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        anchors.bottomMargin: 10
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 10
                            spacing: 4

                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                text: qsTr("Library")
                                font.pixelSize: 11
                                font.bold: true
                                font.letterSpacing: 1.2
                                font.capitalization: Font.AllUppercase
                                color: win.secondary
                                elide: Text.ElideRight
                            }
                            BusyIndicator {
                                objectName: "scanning"
                                Layout.preferredWidth: 22
                                Layout.preferredHeight: 22
                                running: backend.scanning
                                visible: running
                            }
                            IconButton {
                                glyph: "folder"
                                size: 18
                                icon.color: win.secondary
                                tip: qsTr("Choose the library folder (O)")
                                onClicked: backend.chooseLibrary()
                            }
                        }

                        ListView {
                            id: libraryList
                            objectName: "libraries"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 2
                            model: backend.libraries
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar {}

                            delegate: Item {
                                id: libraryRow
                                required property int index
                                required property string name
                                required property int depth
                                required property int trackCount
                                required property bool hasChildren
                                required property bool expanded
                                readonly property bool current: index === backend.selectedLibrary
                                readonly property bool focused: current && win.pane === 0

                                width: ListView.view.width
                                height: win.libraryHeight

                                Rectangle {
                                    anchors.fill: parent
                                    radius: win.small
                                    color: libraryRow.current ? (libraryRow.focused ? win.selection : Qt.alpha(win.selection, 0.55))
                                         : libraryHover.containsMouse ? win.hover : "transparent"
                                    Behavior on color { ColorAnimation { duration: 120 } }
                                }
                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 3
                                    height: libraryRow.focused ? parent.height - 14 : 0
                                    radius: 1.5
                                    color: theme.accent
                                    Behavior on height { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                                }
                                MouseArea {
                                    id: libraryHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: {
                                        win.pane = 0
                                        backend.selectLibrary(libraryRow.index)
                                    }
                                    onDoubleClicked: backend.toggleLibrary(libraryRow.index)
                                }
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 4 + libraryRow.depth * 14
                                    anchors.rightMargin: 8
                                    spacing: 2

                                    IconButton {
                                        Layout.preferredWidth: 26
                                        Layout.preferredHeight: 26
                                        padding: 0
                                        glyph: "chevron"
                                        size: 16
                                        opacity: libraryRow.hasChildren ? 1 : 0
                                        enabled: libraryRow.hasChildren
                                        icon.color: win.secondary
                                        rotation: libraryRow.expanded ? 90 : (win.rightToLeft ? 180 : 0)
                                        Behavior on rotation { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                                        onClicked: backend.toggleLibrary(libraryRow.index)
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignLeft
                                        text: libraryRow.name
                                        elide: Text.ElideRight
                                        font.bold: libraryRow.index === 0 || libraryRow.current
                                        color: libraryRow.current ? (theme.colors.bright_foreground || theme.foreground) : theme.foreground
                                    }
                                    // The count, in a pill that takes the accent when selected.
                                    Rectangle {
                                        Layout.preferredWidth: Math.max(24, countLabel.implicitWidth + 12)
                                        Layout.preferredHeight: 20
                                        radius: Math.min(10, theme.radius)
                                        color: libraryRow.current ? Qt.alpha(theme.accent, 0.22) : Qt.alpha(theme.foreground, 0.06)
                                        Label {
                                            id: countLabel
                                            anchors.centerIn: parent
                                            text: win.count(libraryRow.trackCount)
                                            color: libraryRow.current ? theme.accent : win.secondary
                                            font.pixelSize: 11
                                            font.bold: libraryRow.current
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        anchors.centerIn: parent
                        width: parent.width - 48
                        visible: backend.libraries.count === 0 && !backend.scanning
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: qsTr("No library yet")
                        color: win.secondary
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    color: win.divider
                }

                // The selected library: its cover and name over a blur of
                // the cover, then its tracks.
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        Item {
                            id: hero
                            objectName: "hero"
                            Layout.fillWidth: true
                            Layout.preferredHeight: 232
                            visible: backend.libraries.count > 0

                            Rectangle {
                                anchors.fill: parent
                                gradient: Gradient {
                                    GradientStop { position: 0; color: Qt.alpha(theme.accent, theme.light ? 0.16 : 0.2) }
                                    GradientStop { position: 1; color: theme.background }
                                }
                            }
                            Image {
                                id: heroArt
                                anchors.fill: parent
                                source: backend.selectedArtUrl
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                sourceSize: Qt.size(160, 160)
                                visible: false
                            }
                            MultiEffect {
                                anchors.fill: parent
                                source: heroArt
                                autoPaddingEnabled: false
                                blurEnabled: true
                                blur: 1.0
                                blurMax: 64
                                saturation: 0.15
                                opacity: heroArt.status === Image.Ready && backend.selectedArtUrl !== "" ? (theme.light ? 0.45 : 0.55) : 0
                                Behavior on opacity { NumberAnimation { duration: 300 } }
                            }
                            // Fades the blur into the page, so the list
                            // reads on plain background.
                            Rectangle {
                                anchors.fill: parent
                                gradient: Gradient {
                                    GradientStop { position: 0; color: Qt.alpha(theme.background, 0.25) }
                                    GradientStop { position: 0.6; color: Qt.alpha(theme.background, 0.65) }
                                    GradientStop { position: 1; color: theme.background }
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 28
                                anchors.rightMargin: 24
                                anchors.topMargin: 28
                                anchors.bottomMargin: 18
                                spacing: 24

                                CoverArt {
                                    objectName: "libraryArt"
                                    Layout.preferredWidth: 172
                                    Layout.preferredHeight: 172
                                    Layout.alignment: Qt.AlignBottom
                                    source: backend.selectedArtUrl
                                    radius: theme.radius
                                    layer.enabled: true
                                    layer.effect: MultiEffect {
                                        shadowEnabled: true
                                        shadowBlur: 0.9
                                        shadowOpacity: theme.light ? 0.25 : 0.55
                                        shadowVerticalOffset: 8
                                        autoPaddingEnabled: true
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignBottom
                                    spacing: 2

                                    Label {
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignLeft
                                        text: backend.selectedTrail.length > 0 ? backend.selectedTrail.join(win.rightToLeft ? "  ‹  " : "  ›  ")
                                                                               : qsTr("Library")
                                        font.pixelSize: 12
                                        font.bold: true
                                        font.letterSpacing: 0.6
                                        color: win.secondary
                                        elide: Text.ElideMiddle
                                    }
                                    Label {
                                        objectName: "libraryName"
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignLeft
                                        text: backend.selectedName
                                        font.pixelSize: 38
                                        font.weight: Font.Black
                                        fontSizeMode: Text.HorizontalFit
                                        minimumPixelSize: 22
                                        elide: Text.ElideRight
                                        color: theme.colors.bright_foreground || theme.foreground
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Label {
                                            objectName: "trackCount"
                                            horizontalAlignment: Text.AlignLeft
                                            text: backend.filter !== ""
                                                  ? qsTr("%Ln matches", "", backend.tracks.count)
                                                  : qsTr("%Ln tracks", "", backend.selectedTotal)
                                            color: win.secondary
                                        }
                                        Label {
                                            visible: backend.selectedDuration >= 0 && backend.filter === ""
                                            text: "·"
                                            color: win.secondary
                                        }
                                        Label {
                                            objectName: "totalDuration"
                                            visible: backend.selectedDuration >= 0 && backend.filter === ""
                                            text: backend.selectedDuration >= 0 ? win.span(backend.selectedDuration) : ""
                                            color: win.secondary
                                        }
                                        Label {
                                            visible: backend.selectedChildren > 0 && backend.filter === ""
                                            text: "·"
                                            color: win.secondary
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignLeft
                                            visible: backend.selectedChildren > 0 && backend.filter === ""
                                            text: qsTr("%Ln sub-libraries", "", backend.selectedChildren)
                                            color: win.secondary
                                            elide: Text.ElideRight
                                        }
                                        Item {
                                            Layout.fillWidth: true
                                            visible: !(backend.selectedChildren > 0 && backend.filter === "")
                                        }
                                    }

                                    RowLayout {
                                        Layout.topMargin: 14
                                        spacing: 10

                                        Button {
                                            id: playAllButton
                                            objectName: "playAll"
                                            text: qsTr("Play")
                                            highlighted: true
                                            enabled: backend.tracks.count > 0
                                            focusPolicy: Qt.NoFocus
                                            Material.roundedScale: theme.radius
                                            onClicked: backend.playAll()
                                            // A highlighted button colors its caption by Material's own rule.
                                            contentItem: RowLayout {
                                                spacing: 6
                                                Glyph {
                                                    glyph: "play"
                                                    size: 18
                                                    color: theme.accentForeground
                                                }
                                                Label {
                                                    text: playAllButton.text
                                                    font: playAllButton.font
                                                    color: theme.accentForeground
                                                }
                                            }
                                        }
                                        Button {
                                            id: shuffleAllButton
                                            text: qsTr("Shuffle")
                                            flat: true
                                            enabled: backend.tracks.count > 0
                                            focusPolicy: Qt.NoFocus
                                            Material.roundedScale: theme.radius
                                            onClicked: backend.shuffleAll()
                                            contentItem: RowLayout {
                                                spacing: 6
                                                Glyph {
                                                    glyph: "shuffle"
                                                    size: 16
                                                }
                                                Label {
                                                    text: shuffleAllButton.text
                                                    font: shuffleAllButton.font
                                                }
                                            }
                                        }
                                    }
                                }

                                IconButton {
                                    Layout.alignment: Qt.AlignBottom
                                    glyph: "search"
                                    active: win.searching || backend.filter !== ""
                                    tip: qsTr("Search this library (/)")
                                    onClicked: win.searching || backend.filter !== "" ? win.closeSearch() : win.openSearch()
                                }
                            }
                        }

                        Rectangle {
                            objectName: "problem"
                            Layout.fillWidth: true
                            Layout.leftMargin: 20
                            Layout.rightMargin: 20
                            Layout.topMargin: 12
                            Layout.preferredHeight: problemLabel.implicitHeight + 20
                            visible: backend.problem !== ""
                            radius: win.small
                            color: Qt.alpha(theme.colors.red || "#e05555", 0.15)
                            border.color: Qt.alpha(theme.colors.red || "#e05555", 0.7)

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 4
                                Label {
                                    id: problemLabel
                                    objectName: "problemText"
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignLeft
                                    text: win.problemText()
                                    wrapMode: Text.Wrap
                                }
                                IconButton {
                                    glyph: "close"
                                    size: 16
                                    tip: qsTr("Dismiss (Escape)")
                                    onClicked: backend.clearProblem()
                                }
                            }
                        }

                        TextField {
                            id: searchField
                            objectName: "search"
                            Layout.fillWidth: true
                            Layout.leftMargin: 20
                            Layout.rightMargin: 20
                            Layout.topMargin: 10
                            visible: win.searching || backend.filter !== ""
                            placeholderText: qsTr("Search this library")
                            text: backend.filter
                            Material.roundedScale: theme.radius
                            onTextEdited: backend.filter = text
                            onActiveFocusChanged: if (!activeFocus && text === "") win.searching = false
                            Keys.onEscapePressed: win.closeSearch()
                            Keys.onDownPressed: {
                                win.pane = 1
                                win.contentItem.forceActiveFocus()
                            }
                            Keys.onReturnPressed: {
                                if (backend.tracks.count > 0) {
                                    win.trackRow = 0
                                    backend.playTrack(0)
                                }
                                win.contentItem.forceActiveFocus()
                            }
                        }

                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            ListView {
                                id: trackList
                                objectName: "tracks"
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                anchors.topMargin: 6
                                clip: true
                                spacing: 2
                                model: backend.tracks
                                boundsBehavior: Flickable.StopAtBounds
                                ScrollBar.vertical: ScrollBar {}
                                footer: Item { height: 12 }

                                delegate: Item {
                                    id: trackItem
                                    required property int index
                                    required property string title
                                    required property string folder
                                    required property string path
                                    required property real duration
                                    readonly property bool current: index === win.trackRow
                                    readonly property bool focused: current && win.pane === 1
                                    readonly property bool nowPlaying: path === backend.currentPath

                                    width: ListView.view.width
                                    height: win.trackHeight

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: win.small
                                        color: trackItem.current ? (trackItem.focused ? win.selection : Qt.alpha(win.selection, 0.55))
                                             : trackHover.containsMouse ? win.hover : "transparent"
                                        Behavior on color { ColorAnimation { duration: 120 } }
                                    }
                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 3
                                        height: trackItem.focused ? parent.height - 18 : 0
                                        radius: 1.5
                                        color: theme.accent
                                        Behavior on height { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                                    }
                                    MouseArea {
                                        id: trackHover
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: {
                                            win.pane = 1
                                            win.trackRow = trackItem.index
                                        }
                                        onDoubleClicked: backend.playTrack(trackItem.index)
                                    }
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 14
                                        spacing: 10

                                        // The number, the playing bars, or a play button under the pointer.
                                        Item {
                                            Layout.preferredWidth: 40
                                            Layout.fillHeight: true
                                            Label {
                                                anchors.centerIn: parent
                                                visible: !trackItem.nowPlaying && !trackHover.containsMouse
                                                text: win.count(trackItem.index + 1)
                                                color: win.secondary
                                                font.pixelSize: 12
                                            }
                                            PlayingBars {
                                                anchors.centerIn: parent
                                                visible: trackItem.nowPlaying && !trackHover.containsMouse
                                                running: backend.playing && visible
                                            }
                                            IconButton {
                                                anchors.centerIn: parent
                                                visible: trackHover.containsMouse
                                                glyph: trackItem.nowPlaying && backend.playing ? "pause" : "play"
                                                size: 18
                                                active: trackItem.nowPlaying
                                                onClicked: trackItem.nowPlaying ? backend.togglePlay() : backend.playTrack(trackItem.index)
                                            }
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1
                                            Label {
                                                Layout.fillWidth: true
                                                horizontalAlignment: Text.AlignLeft
                                                text: trackItem.title
                                                elide: Text.ElideRight
                                                color: trackItem.nowPlaying ? theme.accent : theme.foreground
                                                font.weight: trackItem.nowPlaying ? Font.DemiBold : Font.Normal
                                            }
                                            Label {
                                                Layout.fillWidth: true
                                                horizontalAlignment: Text.AlignLeft
                                                visible: trackItem.folder !== ""
                                                text: trackItem.folder
                                                elide: Text.ElideMiddle
                                                color: win.secondary
                                                font.pixelSize: 12
                                            }
                                        }
                                        Label {
                                            objectName: "duration:" + trackItem.title
                                            Layout.minimumWidth: 44
                                            horizontalAlignment: Text.AlignRight
                                            text: trackItem.duration >= 0 ? win.clock(trackItem.duration) : ""
                                            color: trackItem.nowPlaying ? theme.accent : win.secondary
                                            font.pixelSize: 12
                                        }
                                    }
                                }
                            }

                            // Every empty list says why it's empty.
                            ColumnLayout {
                                objectName: "empty"
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 48, 440)
                                visible: trackList.count === 0
                                spacing: 14

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.preferredWidth: 88
                                    Layout.preferredHeight: 88
                                    visible: backend.libraryPath === ""
                                    radius: width / 2
                                    color: Qt.alpha(theme.accent, 0.14)
                                    Glyph {
                                        anchors.centerIn: parent
                                        glyph: "music"
                                        size: 40
                                        color: theme.accent
                                    }
                                }
                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    font.pixelSize: 22
                                    font.bold: true
                                    text: backend.libraryPath === "" ? qsTr("Pick a folder of music")
                                        : backend.scanning && backend.libraries.count === 0 ? qsTr("Looking for music…")
                                        : backend.filter !== "" ? qsTr("Nothing matches “%1”").arg(backend.filter)
                                        : qsTr("No audio files here")
                                }
                                Label {
                                    Layout.fillWidth: true
                                    visible: backend.libraryPath === ""
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    color: win.secondary
                                    text: qsTr("It becomes your library, and every folder inside it a sub-library with its own tracks and everything below it.")
                                }
                                Button {
                                    id: chooseButton
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    visible: backend.libraryPath === ""
                                    text: qsTr("Choose Folder")
                                    highlighted: true
                                    focusPolicy: Qt.NoFocus
                                    Material.roundedScale: theme.radius
                                    onClicked: backend.chooseLibrary()
                                    contentItem: Label {
                                        text: chooseButton.text
                                        font: chooseButton.font
                                        color: theme.accentForeground
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // What's playing: its cover and name, the controls in the middle,
            // and the volume, over a faint blur of the cover.
            Rectangle {
                objectName: "nowPlayingBar"
                Layout.fillWidth: true
                Layout.preferredHeight: 96
                color: win.sidebar
                clip: true

                Image {
                    id: barArt
                    anchors.fill: parent
                    source: backend.artUrl
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    sourceSize: Qt.size(160, 160)
                    visible: false
                }
                MultiEffect {
                    anchors.fill: parent
                    source: barArt
                    autoPaddingEnabled: false
                    blurEnabled: true
                    blur: 1.0
                    blurMax: 64
                    saturation: 0.1
                    opacity: barArt.status === Image.Ready && backend.artUrl !== "" ? (theme.light ? 0.18 : 0.22) : 0
                    Behavior on opacity { NumberAnimation { duration: 300 } }
                }
                Rectangle {
                    anchors.top: parent.top
                    width: parent.width
                    height: 1
                    color: win.divider
                }

                RowLayout {
                    id: bar
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 20
                    spacing: 16
                    readonly property real side: (width - 32) * 0.3

                    // The track.
                    RowLayout {
                        Layout.preferredWidth: bar.side
                        Layout.maximumWidth: bar.side
                        spacing: 14

                        CoverArt {
                            objectName: "nowPlayingArt"
                            Layout.preferredWidth: 68
                            Layout.preferredHeight: 68
                            source: backend.artUrl
                            radius: win.small
                            visible: backend.currentPath !== ""
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                objectName: "nowPlaying"
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                text: backend.currentPath !== "" ? backend.currentTitle : qsTr("Nothing playing")
                                color: backend.currentPath !== "" ? theme.foreground : win.secondary
                                font.weight: backend.currentPath !== "" ? Font.DemiBold : Font.Normal
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                visible: text !== ""
                                text: [backend.currentArtist, backend.currentAlbum].filter(s => s !== "").join(" — ")
                                color: win.secondary
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }
                    }

                    // The controls over the seek bar. Playback controls and
                    // timelines read left to right in every language.
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        LayoutMirroring.enabled: false
                        LayoutMirroring.childrenInherit: true

                        RowLayout {
                            Layout.alignment: Qt.AlignHCenter
                            spacing: 6

                            IconButton {
                                objectName: "shuffleButton"
                                glyph: "shuffle"
                                size: 18
                                active: backend.shuffle
                                icon.color: backend.shuffle ? theme.accent : win.secondary
                                tip: qsTr("Shuffle (S)")
                                onClicked: backend.shuffle = !backend.shuffle
                            }
                            IconButton {
                                glyph: "previous"
                                tip: qsTr("Previous (P)")
                                onClicked: backend.previous()
                            }
                            // The one round thing: a circle at any rounding.
                            RoundButton {
                                id: playButton
                                objectName: "playButton"
                                Layout.preferredWidth: 52
                                Layout.preferredHeight: 52
                                highlighted: true
                                focusPolicy: Qt.NoFocus
                                Material.elevation: 0
                                icon.source: backend.playing ? "qrc:/icons/pause.svg" : "qrc:/icons/play.svg"
                                icon.width: 22
                                icon.height: 22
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
                                tip: qsTr("Next (N)")
                                onClicked: backend.next()
                            }
                            IconButton {
                                objectName: "repeatButton"
                                glyph: backend.repeat === 2 ? "repeat-one" : "repeat"
                                size: 18
                                icon.color: backend.repeat !== 0 ? theme.accent : win.secondary
                                tip: backend.repeat === 2 ? qsTr("Repeating this track (R)")
                                   : backend.repeat === 1 ? qsTr("Repeating the library (R)")
                                   : qsTr("Repeat (R)")
                                onClicked: backend.cycleRepeat()
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.maximumWidth: 640
                            Layout.alignment: Qt.AlignHCenter
                            spacing: 10

                            Label {
                                objectName: "position"
                                Layout.minimumWidth: 40
                                horizontalAlignment: Text.AlignRight
                                text: win.clock(backend.position)
                                color: win.secondary
                                font.pixelSize: 11
                            }
                            SeekBar {
                                id: seekBar
                                objectName: "seek"
                                Layout.fillWidth: true
                                from: 0
                                to: Math.max(1, backend.duration)
                                value: backend.position
                                enabled: backend.duration > 0
                                onMoved: backend.seek(value)
                            }
                            Label {
                                Layout.minimumWidth: 40
                                horizontalAlignment: Text.AlignLeft
                                text: win.clock(backend.duration)
                                color: win.secondary
                                font.pixelSize: 11
                            }
                        }
                    }

                    // The volume.
                    RowLayout {
                        Layout.preferredWidth: bar.side
                        Layout.maximumWidth: bar.side
                        spacing: 4

                        Item { Layout.fillWidth: true }
                        IconButton {
                            glyph: backend.muted || backend.volume === 0 ? "mute" : "volume"
                            size: 18
                            icon.color: win.secondary
                            tip: qsTr("Mute (M)")
                            onClicked: backend.muted = !backend.muted
                        }
                        SeekBar {
                            objectName: "volume"
                            Layout.preferredWidth: 120
                            from: 0
                            to: 1
                            value: backend.muted ? 0 : backend.volume
                            onMoved: backend.volume = value
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 28
        background: Rectangle {
            color: win.sidebar
            border.color: win.divider
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 7
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Shortcuts")
                font.pixelSize: 20
                font.bold: true
                Layout.bottomMargin: 10
            }

            Repeater {
                model: [
                    { keys: "Space", action: qsTr("Play or pause") },
                    { keys: "Enter", action: qsTr("Play the selected track, or the whole library") },
                    { keys: "N / P", action: qsTr("Next or previous track") },
                    { keys: "← / →", action: qsTr("Seek 5 seconds, or fold the library tree") },
                    { keys: "Shift ← / →", action: qsTr("Seek 30 seconds") },
                    { keys: "↑ / ↓", action: qsTr("Move through the list") },
                    { keys: "Tab", action: qsTr("Switch between libraries and tracks") },
                    { keys: "/", action: qsTr("Search this library") },
                    { keys: "S", action: qsTr("Shuffle") },
                    { keys: "R", action: qsTr("Repeat off, the library, or this track") },
                    { keys: "+ / −", action: qsTr("Volume up or down") },
                    { keys: "M", action: qsTr("Mute") },
                    { keys: "O", action: qsTr("Choose the library folder") },
                    { keys: "F5", action: qsTr("Look for new music") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 20

                    // Each key in a small keycap.
                    Item {
                        Layout.preferredWidth: 104
                        Layout.preferredHeight: 24
                        Rectangle {
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            width: keyLabel.implicitWidth + 14
                            height: 24
                            radius: win.small
                            color: Qt.alpha(theme.foreground, 0.07)
                            border.color: Qt.alpha(theme.foreground, 0.12)
                            Label {
                                id: keyLabel
                                anchors.centerIn: parent
                                text: modelData.keys
                                color: theme.accent
                                font.pixelSize: 12
                                font.bold: true
                            }
                        }
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
