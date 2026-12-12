import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1100
    height: 720
    minimumWidth: 760
    minimumHeight: 480
    visible: true
    title: backend.currentPath !== "" ? backend.currentTitle + " — Crate" : "Crate"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property color secondary: theme.colors.dark_foreground || theme.foreground
    readonly property color divider: theme.colors.muted || theme.colors.selection || theme.foreground
    readonly property color selection: theme.colors.selection || theme.accent

    // Which side the keyboard moves through: 0 the libraries, 1 the tracks.
    property int pane: 1
    // The track the keyboard is on, which isn't always the one playing.
    property int trackRow: 0
    property bool searching: false
    // Single-key shortcuts are off while the search field has the keyboard.
    readonly property bool typing: searchField.activeFocus
    readonly property int trackHeight: 48
    readonly property int libraryHeight: 34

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

    function problemText() {
        switch (backend.problem) {
        case "missing-library": return qsTr("The folder %1 doesn't exist any more.").arg(backend.problemDetail)
        case "unreadable-library": return qsTr("Can't read the folder %1.").arg(backend.problemDetail)
        case "play-failed": return qsTr("Can't play %1").arg(backend.problemDetail)
        case "picker-failed": return qsTr("Can't open the folder picker: %1").arg(backend.problemDetail)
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
    // Left and Right fold the library tree while it has the keyboard, and
    // seek otherwise; mirrored in a right-to-left language.
    Shortcut {
        sequence: "Left"; enabled: !win.typing
        onActivated: win.pane === 0 ? (win.rightToLeft ? win.right() : win.left()) : backend.seekBy(win.rightToLeft ? 5000 : -5000)
    }
    Shortcut {
        sequence: "Right"; enabled: !win.typing
        onActivated: win.pane === 0 ? (win.rightToLeft ? win.left() : win.right()) : backend.seekBy(win.rightToLeft ? -5000 : 5000)
    }
    Shortcut { sequence: "Shift+Left"; enabled: !win.typing; onActivated: backend.seekBy(win.rightToLeft ? 30000 : -30000) }
    Shortcut { sequence: "Shift+Right"; enabled: !win.typing; onActivated: backend.seekBy(win.rightToLeft ? -30000 : 30000) }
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
                    Layout.preferredWidth: 300
                    Layout.fillHeight: true
                    color: theme.colors.lighter_background || theme.background

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 8
                            spacing: 4

                            Label {
                                horizontalAlignment: Text.AlignLeft
                                Layout.fillWidth: true
                                text: qsTr("Library")
                                font.pixelSize: 12
                                font.bold: true
                                font.capitalization: Font.AllUppercase
                                color: win.secondary
                                elide: Text.ElideRight
                            }
                            BusyIndicator {
                                objectName: "scanning"
                                Layout.preferredWidth: 24
                                Layout.preferredHeight: 24
                                running: backend.scanning
                                visible: running
                            }
                            IconButton {
                                glyph: "folder"
                                size: 18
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

                                width: ListView.view.width
                                height: win.libraryHeight

                                Rectangle {
                                    anchors.fill: parent
                                    radius: Math.min(4, theme.radius)
                                    color: libraryRow.current ? win.selection
                                         : libraryHover.containsMouse ? Qt.alpha(win.selection, 0.4) : "transparent"
                                    opacity: libraryRow.current && win.pane !== 0 ? 0.55 : 1
                                }
                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 3
                                    height: parent.height - 12
                                    radius: Math.min(2, theme.radius)
                                    color: theme.accent
                                    visible: libraryRow.current && win.pane === 0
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
                                    anchors.leftMargin: 4 + libraryRow.depth * 16
                                    anchors.rightMargin: 10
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
                                        onClicked: backend.toggleLibrary(libraryRow.index)
                                    }
                                    Label {
                                        horizontalAlignment: Text.AlignLeft
                                        Layout.fillWidth: true
                                        text: libraryRow.name
                                        elide: Text.ElideRight
                                        font.bold: libraryRow.index === 0
                                    }
                                    Label {
                                        text: win.count(libraryRow.trackCount)
                                        color: win.secondary
                                        font.pixelSize: 12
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

                // The selected library's tracks.
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 16
                        anchors.bottomMargin: 8
                        spacing: 8

                        Rectangle {
                            objectName: "problem"
                            Layout.fillWidth: true
                            Layout.preferredHeight: problemLabel.implicitHeight + 20
                            visible: backend.problem !== ""
                            radius: Math.min(4, theme.radius)
                            color: Qt.alpha(theme.colors.red || "#e05555", 0.18)
                            border.color: theme.colors.red || "#e05555"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 4
                                Label {
                                    horizontalAlignment: Text.AlignLeft
                                    id: problemLabel
                                    objectName: "problemText"
                                    Layout.fillWidth: true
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

                        RowLayout {
                            Layout.fillWidth: true
                            visible: backend.libraries.count > 0
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Label {
                                    horizontalAlignment: Text.AlignLeft
                                    objectName: "libraryName"
                                    Layout.fillWidth: true
                                    text: backend.selectedName
                                    font.pixelSize: 26
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                Label {
                                    horizontalAlignment: Text.AlignLeft
                                    objectName: "trackCount"
                                    Layout.fillWidth: true
                                    text: backend.filter !== ""
                                          ? qsTr("%Ln matches", "", backend.tracks.count)
                                          : qsTr("%Ln tracks", "", backend.selectedTotal)
                                    color: win.secondary
                                    elide: Text.ElideRight
                                }
                            }
                            IconButton {
                                glyph: "search"
                                active: win.searching || backend.filter !== ""
                                tip: qsTr("Search this library (/)")
                                onClicked: win.searching || backend.filter !== "" ? win.closeSearch() : win.openSearch()
                            }
                        }

                        TextField {
                            id: searchField
                            objectName: "search"
                            Layout.fillWidth: true
                            Layout.topMargin: 6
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
                                clip: true
                                model: backend.tracks
                                boundsBehavior: Flickable.StopAtBounds
                                ScrollBar.vertical: ScrollBar {}

                                delegate: Item {
                                    id: trackItem
                                    required property int index
                                    required property string title
                                    required property string folder
                                    required property string path
                                    readonly property bool current: index === win.trackRow
                                    readonly property bool nowPlaying: path === backend.currentPath

                                    width: ListView.view.width
                                    height: win.trackHeight

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Math.min(4, theme.radius)
                                        color: trackItem.current ? win.selection
                                             : trackHover.containsMouse ? Qt.alpha(win.selection, 0.4) : "transparent"
                                        opacity: trackItem.current && win.pane !== 1 ? 0.55 : 1
                                    }
                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 3
                                        height: parent.height - 14
                                        radius: Math.min(2, theme.radius)
                                        color: theme.accent
                                        visible: trackItem.current && win.pane === 1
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
                                        anchors.rightMargin: 12
                                        spacing: 8

                                        Item {
                                            Layout.preferredWidth: 40
                                            Layout.fillHeight: true
                                            Label {
                                                anchors.centerIn: parent
                                                visible: !trackItem.nowPlaying
                                                text: win.count(trackItem.index + 1)
                                                color: win.secondary
                                                font.pixelSize: 12
                                            }
                                            IconButton {
                                                anchors.centerIn: parent
                                                visible: trackItem.nowPlaying
                                                glyph: backend.playing ? "pause" : "play"
                                                size: 18
                                                active: true
                                                onClicked: backend.togglePlay()
                                            }
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 0
                                            Label {
                                                horizontalAlignment: Text.AlignLeft
                                                Layout.fillWidth: true
                                                text: trackItem.title
                                                elide: Text.ElideRight
                                                color: trackItem.nowPlaying ? theme.accent : theme.foreground
                                                font.bold: trackItem.nowPlaying
                                            }
                                            Label {
                                                horizontalAlignment: Text.AlignLeft
                                                Layout.fillWidth: true
                                                visible: trackItem.folder !== ""
                                                text: trackItem.folder
                                                elide: Text.ElideMiddle
                                                color: win.secondary
                                                font.pixelSize: 12
                                            }
                                        }
                                    }
                                }
                            }

                            // Every empty list says why it's empty.
                            ColumnLayout {
                                objectName: "empty"
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 32, 420)
                                visible: trackList.count === 0
                                spacing: 12

                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    font.pixelSize: 20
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

            // What's playing, and the controls.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 104
                color: theme.colors.dark_background || theme.background

                Rectangle {
                    anchors.top: parent.top
                    width: parent.width
                    height: 1
                    color: win.divider
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    anchors.topMargin: 6
                    anchors.bottomMargin: 10
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        Label {
                            objectName: "position"
                            Layout.minimumWidth: 44
                            horizontalAlignment: Text.AlignRight
                            text: win.clock(backend.position)
                            color: win.secondary
                            font.pixelSize: 12
                        }
                        Slider {
                            id: seekBar
                            objectName: "seek"
                            Layout.fillWidth: true
                            from: 0
                            to: Math.max(1, backend.duration)
                            value: backend.position
                            enabled: backend.duration > 0
                            focusPolicy: Qt.NoFocus
                            onMoved: backend.seek(value)
                        }
                        Label {
                            Layout.minimumWidth: 44
                            text: win.clock(backend.duration)
                            color: win.secondary
                            font.pixelSize: 12
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        IconButton {
                            glyph: "previous"
                            tip: qsTr("Previous (P)")
                            onClicked: backend.previous()
                        }
                        IconButton {
                            objectName: "playButton"
                            glyph: backend.playing ? "pause" : "play"
                            size: 30
                            active: true
                            tip: qsTr("Play or pause (Space)")
                            onClicked: backend.togglePlay()
                        }
                        IconButton {
                            glyph: "next"
                            tip: qsTr("Next (N)")
                            onClicked: backend.next()
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            spacing: 0
                            Label {
                                horizontalAlignment: Text.AlignLeft
                                objectName: "nowPlaying"
                                Layout.fillWidth: true
                                text: backend.currentPath !== "" ? backend.currentTitle : qsTr("Nothing playing")
                                color: backend.currentPath !== "" ? theme.foreground : win.secondary
                                font.bold: backend.currentPath !== ""
                                elide: Text.ElideRight
                            }
                            Label {
                                horizontalAlignment: Text.AlignLeft
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: [backend.currentArtist, backend.currentAlbum].filter(s => s !== "").join(" — ")
                                color: win.secondary
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }

                        IconButton {
                            objectName: "shuffleButton"
                            glyph: "shuffle"
                            active: backend.shuffle
                            icon.color: backend.shuffle ? theme.accent : win.secondary
                            tip: qsTr("Shuffle (S)")
                            onClicked: backend.shuffle = !backend.shuffle
                        }
                        IconButton {
                            objectName: "repeatButton"
                            glyph: backend.repeat === 2 ? "repeat-one" : "repeat"
                            icon.color: backend.repeat !== 0 ? theme.accent : win.secondary
                            tip: backend.repeat === 2 ? qsTr("Repeating this track (R)")
                               : backend.repeat === 1 ? qsTr("Repeating the library (R)")
                               : qsTr("Repeat (R)")
                            onClicked: backend.cycleRepeat()
                        }
                        IconButton {
                            Layout.leftMargin: 8
                            glyph: backend.muted || backend.volume === 0 ? "mute" : "volume"
                            icon.color: win.secondary
                            tip: qsTr("Mute (M)")
                            onClicked: backend.muted = !backend.muted
                        }
                        Slider {
                            objectName: "volume"
                            Layout.preferredWidth: 120
                            from: 0
                            to: 1
                            value: backend.muted ? 0 : backend.volume
                            focusPolicy: Qt.NoFocus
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
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: win.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 6
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Shortcuts")
                font.pixelSize: 18
                font.bold: true
                Layout.bottomMargin: 8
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
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 96
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
