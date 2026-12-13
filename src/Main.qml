import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Effects
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1180
    height: 760
    minimumWidth: mini ? 420 : 820
    minimumHeight: mini ? 140 : 520
    visible: true
    title: backend.currentPath !== "" ? backend.currentTitle + " — Crate" : "Crate"
    color: theme.background
    font.pixelSize: px(14)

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

    // Which side the keyboard moves through: 0 the libraries, 1 the tracks,
    // 2 the Up Next panel while it shows.
    property int pane: 1
    // The rows the keyboard is on, which aren't always the one playing.
    property int trackRow: 0
    property int queueRow: 0
    property bool searching: false
    property bool showQueue: false
    // Only the bar, in a small window.
    property bool mini: false
    property size fullSize: Qt.size(1180, 760)
    // Only what's playing, full screen; and how the window was before.
    property bool cinema: false
    property int windowedVisibility: Window.Windowed
    property bool cinemaFullScreen: false
    // The library and its lists show, so keys move through them.
    readonly property bool browsing: !mini && !cinema
    // Single-key shortcuts are off while the search field has the keyboard.
    readonly property bool typing: searchField.activeFocus
    readonly property int trackHeight: px(52)
    readonly property int libraryHeight: px(36)
    readonly property int barHeight: px(96)
    // The page shows a library, rather than a search or the favorites.
    readonly property bool onLibrary: backend.view === 0 && backend.filter === ""
    readonly property int cardCount: backend.filter === "" ? backend.cards.length : 0
    readonly property bool favoriteLibrary: backend.favorites.indexOf(backend.selectedPath) >= 0

    // Type and rows follow the desktop's text size.
    function px(n) {
        return Math.round(n * textSize.scale)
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

    function timeOfDay(when) {
        void translator.language
        return Qt.locale().toString(when, Qt.locale().timeFormat(Locale.ShortFormat))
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

    function noticeText(kind, n) {
        switch (kind) {
        case "queued": return qsTr("Added %Ln tracks to the queue", "", n)
        case "play-next": return qsTr("%Ln tracks will play next", "", n)
        case "copied": return qsTr("Copied the path")
        case "favorited": return qsTr("Added to favorites")
        case "unfavorited": return qsTr("Removed from favorites")
        case "sleep": return n === 0 ? qsTr("Sleep timer off")
                           : n < 0 ? qsTr("Stopping after this track")
                           : qsTr("Stopping in %Ln minutes", "", n)
        case "slept": return qsTr("Paused by the sleep timer")
        case "resumed": return qsTr("Picking up at %1, where you left it").arg(clock(n * 1000))
        case "speed": return qsTr("Playing at %1").arg(speedText(n / 100))
        case "loop-start": return qsTr("Passage from %1: press B again where it ends").arg(clock(backend.loopStart))
        case "loop-set": return n > 0 ? qsTr("Playing %1 to %2, %Ln times", "", n).arg(clock(backend.loopStart)).arg(clock(backend.loopEnd))
                                      : qsTr("Playing %1 to %2 over and over").arg(clock(backend.loopStart)).arg(clock(backend.loopEnd))
        case "loop-cleared": return qsTr("Passage let go")
        case "loop-done": return qsTr("Played the passage %Ln times", "", n)
        case "repeat-times": return n > 0 ? qsTr("Repeating a track or passage %Ln times", "", n)
                                          : qsTr("Repeating a track or passage with no end")
        case "repeat-done": return qsTr("Played this track %Ln times", "", n)
        case "gain": return n === 0 ? qsTr("Volume leveling off")
                          : n === 1 ? qsTr("Leveling each track's volume")
                          : qsTr("Leveling each album's volume")
        }
        return ""
    }

    function sleepTip() {
        if (backend.sleepMinutes < 0)
            return qsTr("Stopping after this track (T)")
        if (backend.sleepMinutes > 0)
            return qsTr("Stopping at %1 (T)").arg(timeOfDay(backend.sleepEndsAt))
        return qsTr("Sleep timer (T)")
    }

    function gainTip() {
        return backend.replayGain === 1 ? qsTr("Leveling each track's volume (G)")
             : backend.replayGain === 2 ? qsTr("Leveling each album's volume (G)")
             : qsTr("Volume leveling (G)")
    }

    // A speed as people say it: "1×", "1.25×".
    function speedText(rate) {
        void translator.language
        const hundredths = Math.round(rate * 100)
        const places = hundredths % 100 === 0 ? 0 : hundredths % 10 === 0 ? 1 : 2
        return qsTr("%1×").arg(rate.toLocaleString(Qt.locale(), 'f', places))
    }

    function speedTip() {
        return backend.speed !== 1 ? qsTr("Playing at %1 ([ slower, ] faster)").arg(speedText(backend.speed))
                                   : qsTr("Speed ([ slower, ] faster)")
    }

    function loopTip() {
        if (backend.loopEnd >= 0)
            return backend.repeatTimes > 0
                 ? qsTr("Playing %1 to %2, %Ln times: B lets it go", "", backend.repeatTimes)
                       .arg(clock(backend.loopStart)).arg(clock(backend.loopEnd))
                 : qsTr("Playing %1 to %2 over and over: B lets it go").arg(clock(backend.loopStart)).arg(clock(backend.loopEnd))
        if (backend.loopStart >= 0)
            return qsTr("From %1: B again where the passage ends").arg(clock(backend.loopStart))
        return qsTr("Repeat a passage: B where it starts, B where it ends")
    }

    function timesTip() {
        return backend.repeatTimes > 0 ? qsTr("Repeating a track or passage %Ln times (Shift+R)", "", backend.repeatTimes)
                                       : qsTr("Repeating a track or passage with no end (Shift+R)")
    }

    function paneCount() {
        return showQueue ? 3 : 2
    }

    function move(by) {
        if (pane === 0) {
            backend.selectLibrary(Math.max(0, Math.min(backend.libraries.count - 1, backend.selectedLibrary + by)))
        } else if (pane === 1 && backend.tracks.count > 0) {
            trackRow = Math.max(0, Math.min(backend.tracks.count - 1, trackRow + by))
        } else if (pane === 2 && backend.upNext.count > 0) {
            queueRow = Math.max(0, Math.min(backend.upNext.count - 1, queueRow + by))
        }
    }

    function page() {
        const list = pane === 0 ? libraryList : pane === 1 ? trackList : queueList
        return Math.max(1, Math.floor(list.height / (pane === 0 ? libraryHeight : trackHeight)) - 1)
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
        } else if (pane === 1) {
            backend.playTrack(trackRow)
        } else {
            backend.playFromQueue(queueRow)
            queueRow = 0
        }
    }

    // A on a track or library adds it to the queue; Shift+A plays it next.
    function enqueue(next) {
        if (pane === 0)
            backend.queueLibrary(backend.selectedLibrary, next)
        else if (pane === 1)
            backend.queueTrack(trackRow, next)
    }

    // Scrolls the track under the cursor into view; at the first track, all
    // the way up, so the cards above the list show too.
    function showTrackRow() {
        if (trackRow === 0)
            trackList.positionViewAtBeginning()
        else
            trackList.positionViewAtIndex(trackRow, ListView.Contain)
    }

    // F stars the row the keyboard is on, or takes its star away.
    function toggleFavorite() {
        if (pane === 0)
            backend.toggleFavorite(backend.selectedPath)
        else if (pane === 1)
            backend.toggleFavorite(backend.tracks.pathAt(trackRow))
        else if (pane === 2)
            backend.toggleFavorite(backend.upNext.pathAt(queueRow))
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

    function toggleQueue() {
        showQueue = !showQueue
        queueRow = 0
        if (!showQueue && pane === 2)
            pane = 1
    }

    function toggleMini() {
        if (cinema)
            closeCinema()
        if (!mini) {
            fullSize = Qt.size(width, height)
            mini = true
            // A floating window takes this size; a tiled one keeps its tile.
            width = 560
            height = px(150)
        } else {
            mini = false
            width = fullSize.width
            height = fullSize.height
        }
    }

    function openCinema() {
        if (cinema)
            return
        if (mini)
            toggleMini()
        windowedVisibility = visibility === Window.FullScreen ? Window.FullScreen
                           : visibility === Window.Maximized ? Window.Maximized : Window.Windowed
        cinemaFullScreen = false
        // Single keys act on the music again, not the search field.
        win.contentItem.forceActiveFocus()
        cinema = true
        showFullScreen()
    }

    function closeCinema() {
        if (!cinema)
            return
        cinema = false
        cinemaView.queueOpen = false
        if (visibility !== windowedVisibility)
            visibility = windowedVisibility
    }

    // Leaving full screen some other way, as the compositor's own key does,
    // leaves the view too.
    onVisibilityChanged: {
        if (!cinema)
            return
        if (win.visibility === Window.FullScreen)
            cinemaFullScreen = true
        else if (cinemaFullScreen && win.visibility !== Window.Minimized && win.visibility !== Window.Hidden)
            cinema = false
    }

    // The actions menu for the row the keyboard is on.
    function openMenu() {
        if (pane === 0 && backend.libraries.count > 0)
            actions.show("library", backend.selectedLibrary, "", libraryList.currentItemAt(backend.selectedLibrary))
        else if (pane === 1 && backend.tracks.count > 0)
            actions.show("track", trackRow, "", trackList.itemAtIndex(trackRow))
        else if (pane === 2 && backend.upNext.count > 0)
            actions.show("queue", queueRow, "", queueList.itemAtIndex(queueRow))
    }

    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !win.typing; onActivated: Qt.quit() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; enabled: !win.typing; onActivated: backend.togglePlay() }
    Shortcut { sequence: "Return"; enabled: !win.typing && win.browsing; onActivated: win.activate() }
    Shortcut { sequence: "Enter"; enabled: !win.typing && win.browsing; onActivated: win.activate() }
    Shortcut { sequence: "Tab"; enabled: !win.typing && win.browsing; onActivated: win.pane = (win.pane + 1) % win.paneCount() }
    Shortcut {
        sequence: "Backtab"; enabled: !win.typing && win.browsing
        onActivated: win.pane = (win.pane + win.paneCount() - 1) % win.paneCount()
    }
    Shortcut { sequence: "Up"; enabled: !win.typing && win.browsing; onActivated: win.move(-1) }
    Shortcut { sequence: "Down"; enabled: !win.typing && win.browsing; onActivated: win.move(1) }
    Shortcut { sequence: "PgUp"; enabled: !win.typing && win.browsing; onActivated: win.move(-win.page()) }
    Shortcut { sequence: "PgDown"; enabled: !win.typing && win.browsing; onActivated: win.move(win.page()) }
    Shortcut { sequence: "Home"; enabled: !win.typing && win.browsing; onActivated: win.move(-1000000) }
    Shortcut { sequence: "End"; enabled: !win.typing && win.browsing; onActivated: win.move(1000000) }
    // Left and Right fold the library tree while it has the keyboard, which
    // mirrors in a right-to-left language, and seek otherwise, along the
    // timeline, which doesn't.
    Shortcut {
        sequence: "Left"; enabled: !win.typing
        onActivated: win.pane === 0 && win.browsing ? (win.rightToLeft ? win.right() : win.left()) : backend.seekBy(-5000)
    }
    Shortcut {
        sequence: "Right"; enabled: !win.typing
        onActivated: win.pane === 0 && win.browsing ? (win.rightToLeft ? win.left() : win.right()) : backend.seekBy(5000)
    }
    Shortcut { sequence: "Shift+Left"; enabled: !win.typing; onActivated: backend.seekBy(-30000) }
    Shortcut { sequence: "Shift+Right"; enabled: !win.typing; onActivated: backend.seekBy(30000) }
    Shortcut { sequence: "N"; enabled: !win.typing; onActivated: backend.next() }
    Shortcut { sequence: "P"; enabled: !win.typing; onActivated: backend.previous() }
    Shortcut { sequence: "S"; enabled: !win.typing; onActivated: backend.shuffle = !backend.shuffle }
    Shortcut { sequence: "R"; enabled: !win.typing; onActivated: backend.cycleRepeat() }
    Shortcut { sequence: "Shift+R"; enabled: !win.typing; onActivated: backend.cycleRepeatTimes() }
    Shortcut { sequence: "B"; enabled: !win.typing; onActivated: backend.markLoop() }
    Shortcut { sequence: "["; enabled: !win.typing; onActivated: backend.changeSpeed(-1) }
    Shortcut { sequence: "]"; enabled: !win.typing; onActivated: backend.changeSpeed(1) }
    Shortcut { sequences: ["+", "="]; enabled: !win.typing; onActivated: backend.changeVolume(0.05) }
    Shortcut { sequence: "-"; enabled: !win.typing; onActivated: backend.changeVolume(-0.05) }
    Shortcut { sequence: "M"; enabled: !win.typing; onActivated: backend.muted = !backend.muted }
    Shortcut { sequence: "Ctrl+M"; onActivated: win.toggleMini() }
    Shortcut { sequence: "F11"; onActivated: win.cinema ? win.closeCinema() : win.openCinema() }
    // In full screen, up and down turn the volume.
    Shortcut { sequence: "Up"; enabled: win.cinema; onActivated: backend.changeVolume(0.05) }
    Shortcut { sequence: "U"; enabled: !win.typing && win.cinema; onActivated: cinemaView.queueOpen = !cinemaView.queueOpen }
    Shortcut { sequence: "Down"; enabled: win.cinema; onActivated: backend.changeVolume(-0.05) }
    Shortcut { sequence: "O"; enabled: !win.typing; onActivated: backend.chooseLibrary() }
    Shortcut { sequence: "F5"; onActivated: backend.rescan() }
    Shortcut { sequence: "L"; enabled: !win.typing; onActivated: { if (win.mini) win.toggleMini(); win.closeCinema(); win.pane = 1; backend.revealCurrent() } }
    Shortcut { sequence: "U"; enabled: !win.typing && win.browsing; onActivated: win.toggleQueue() }
    Shortcut { sequence: "A"; enabled: !win.typing && win.browsing; onActivated: win.enqueue(false) }
    Shortcut { sequence: "Shift+A"; enabled: !win.typing && win.browsing; onActivated: win.enqueue(true) }
    Shortcut {
        sequence: "Delete"; enabled: !win.typing && win.browsing && win.pane === 2
        onActivated: if (win.queueRow > 0) backend.removeFromQueue(win.queueRow)
    }
    Shortcut { sequence: "G"; enabled: !win.typing; onActivated: backend.cycleReplayGain() }
    Shortcut { sequence: "T"; enabled: !win.typing; onActivated: backend.cycleSleep() }
    Shortcut { sequence: "F"; enabled: !win.typing && win.browsing; onActivated: win.toggleFavorite() }
    Shortcut { sequence: "Shift+F"; enabled: !win.typing && win.browsing; onActivated: { win.pane = 1; backend.showFavorites() } }
    Shortcut { sequence: "H"; enabled: !win.typing && win.browsing; onActivated: { win.pane = 1; backend.showRecent() } }
    Shortcut { sequences: ["Menu", "Shift+F10"]; enabled: !win.typing && win.browsing; onActivated: win.openMenu() }
    Shortcut { sequence: "/"; enabled: !win.typing && win.browsing; onActivated: win.openSearch() }
    Shortcut { sequences: [StandardKey.Find]; enabled: win.browsing; onActivated: win.openSearch() }
    Shortcut {
        sequence: "Escape"; enabled: !win.typing
        onActivated: win.cinema ? (cinemaView.queueOpen ? cinemaView.queueOpen = false : win.closeCinema())
                   : backend.filter !== "" ? win.closeSearch() : backend.clearProblem()
    }

    // The cursor lands on the playing track when a library shows it, and on
    // the first track otherwise.
    Connections {
        target: backend.tracks
        function onModelReset() {
            const playing = backend.tracks.rowOfPath(backend.currentPath)
            win.trackRow = playing >= 0 && backend.filter === "" ? playing : 0
            win.showTrackRow()
        }
    }
    Connections {
        target: backend.upNext
        function onModelReset() { win.queueRow = Math.min(win.queueRow, Math.max(0, backend.upNext.count - 1)) }
    }
    Connections {
        target: backend
        function onSelectedLibraryChanged() { libraryList.positionViewAtIndex(backend.selectedLibrary, ListView.Contain) }
        function onRevealed(path) {
            const row = backend.tracks.rowOfPath(path)
            if (row >= 0)
                win.trackRow = row
        }
        function onNotice(kind, n) { toast.show(win.noticeText(kind, n)) }
    }
    onTrackRowChanged: showTrackRow()
    onQueueRowChanged: queueList.positionViewAtIndex(queueRow, ListView.Contain)

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            // Under the full-screen view once it has faded in.
            visible: !win.mini && !(win.cinema && cinemaView.opacity === 1)

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // The library tree.
                Rectangle {
                    Layout.preferredWidth: win.px(292)
                    Layout.fillHeight: true
                    color: win.sidebar

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.topMargin: 14
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        anchors.bottomMargin: 10
                        spacing: 6

                        NavEntry {
                            objectName: "favoritesEntry"
                            Layout.fillWidth: true
                            visible: backend.libraries.count > 0
                            glyph: "star"
                            label: qsTr("Favorites")
                            count: backend.favorites.length > 0 ? win.count(backend.favorites.length) : ""
                            current: backend.view === 1 && backend.filter === ""
                            onActivated: { win.pane = 1; backend.showFavorites() }
                        }
                        NavEntry {
                            objectName: "recentEntry"
                            Layout.fillWidth: true
                            visible: backend.libraries.count > 0
                            glyph: "history"
                            label: qsTr("Recently played")
                            current: backend.view === 2 && backend.filter === ""
                            onActivated: { win.pane = 1; backend.showRecent() }
                        }
                        Item {
                            Layout.preferredHeight: 8
                            visible: backend.libraries.count > 0
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 10
                            spacing: 4

                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                text: qsTr("Library")
                                font.pixelSize: win.px(11)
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
                            spacing: 0
                            model: backend.libraries
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar {}

                            // How far each level of the tree steps in, and
                            // the space its fold arrow takes.
                            readonly property int step: win.px(16)
                            readonly property int arrow: win.px(18)

                            function currentItemAt(row) { return itemAtIndex(row) }

                            // The root reads as the library's own heading: its
                            // picture, name and size. The libraries inside it
                            // follow as a tree, with a faint line down each
                            // level that's open.
                            delegate: Item {
                                id: libraryRow
                                required property int index
                                required property string name
                                required property string path
                                required property string art
                                required property int depth
                                required property int trackCount
                                required property bool hasChildren
                                required property bool expanded
                                readonly property bool root: depth === 0
                                readonly property bool current: index === backend.selectedLibrary && backend.view === 0
                                readonly property bool focused: current && win.pane === 0
                                readonly property int indent: root ? 0 : 6 + (depth - 1) * libraryList.step

                                width: ListView.view.width
                                height: root ? win.px(64) + 8 : win.px(38)

                                Repeater {
                                    model: Math.max(0, libraryRow.depth - 1)
                                    Rectangle {
                                        required property int index
                                        anchors.left: parent.left
                                        anchors.leftMargin: 6 + index * libraryList.step + libraryList.arrow / 2
                                        width: 1
                                        height: libraryRow.height
                                        color: Qt.alpha(theme.foreground, 0.1)
                                    }
                                }

                                Rectangle {
                                    id: rowBackground
                                    anchors.fill: parent
                                    anchors.topMargin: 1
                                    anchors.bottomMargin: libraryRow.root ? 9 : 1
                                    anchors.leftMargin: libraryRow.root ? 0 : libraryRow.indent + libraryList.arrow - 2
                                    radius: win.small
                                    color: libraryRow.current ? (libraryRow.focused ? win.selection : Qt.alpha(win.selection, 0.6))
                                         : libraryHover.containsMouse ? win.hover : "transparent"
                                    Behavior on color { ColorAnimation { duration: 120 } }

                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 3
                                        height: libraryRow.focused ? parent.height - 12 : 0
                                        radius: 1.5
                                        color: theme.accent
                                        Behavior on height { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                                    }
                                }
                                // The heading's rule, under the root.
                                Rectangle {
                                    visible: libraryRow.root
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 4
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.leftMargin: 6
                                    anchors.rightMargin: 6
                                    height: 1
                                    color: win.divider
                                }
                                MouseArea {
                                    id: libraryHover
                                    anchors.fill: rowBackground
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: mouse => {
                                        win.pane = 0
                                        backend.selectLibrary(libraryRow.index)
                                        if (mouse.button === Qt.RightButton)
                                            actions.show("library", libraryRow.index, libraryRow.path, libraryRow)
                                    }
                                    onDoubleClicked: mouse => {
                                        if (mouse.button === Qt.LeftButton)
                                            backend.toggleLibrary(libraryRow.index)
                                    }
                                }

                                // A library inside the root.
                                RowLayout {
                                    visible: !libraryRow.root
                                    anchors.fill: parent
                                    anchors.leftMargin: libraryRow.indent
                                    anchors.rightMargin: 10
                                    spacing: 0

                                    Item {
                                        Layout.preferredWidth: libraryList.arrow
                                        Layout.fillHeight: true
                                        Glyph {
                                            anchors.centerIn: parent
                                            visible: libraryRow.hasChildren
                                            glyph: "chevron"
                                            size: win.px(14)
                                            color: win.secondary
                                            rotation: libraryRow.expanded ? 90 : (win.rightToLeft ? 180 : 0)
                                            Behavior on rotation { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            enabled: libraryRow.hasChildren
                                            onClicked: backend.toggleLibrary(libraryRow.index)
                                        }
                                    }
                                    LibraryThumb {
                                        Layout.leftMargin: 6
                                        Layout.preferredWidth: win.px(26)
                                        Layout.preferredHeight: win.px(26)
                                        name: libraryRow.name
                                        source: libraryRow.art
                                        radius: win.small
                                        pixelSize: win.px(10)
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        Layout.leftMargin: 10
                                        horizontalAlignment: Text.AlignLeft
                                        text: libraryRow.name
                                        elide: Text.ElideRight
                                        font.weight: libraryRow.current ? Font.DemiBold : Font.Normal
                                        color: libraryRow.current ? (theme.colors.bright_foreground || theme.foreground) : theme.foreground
                                    }
                                    Label {
                                        Layout.leftMargin: 8
                                        text: win.count(libraryRow.trackCount)
                                        color: libraryRow.current ? theme.accent : win.secondary
                                        font.pixelSize: win.px(11)
                                        font.features: { "tnum": 1 }
                                    }
                                }

                                // The root, as the heading.
                                RowLayout {
                                    visible: libraryRow.root
                                    anchors.fill: rowBackground
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 4
                                    spacing: 12

                                    LibraryThumb {
                                        Layout.preferredWidth: win.px(44)
                                        Layout.preferredHeight: win.px(44)
                                        name: libraryRow.name
                                        source: libraryRow.art
                                        radius: win.small
                                        pixelSize: win.px(16)
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1
                                        Label {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignLeft
                                            text: libraryRow.name
                                            elide: Text.ElideRight
                                            font.pixelSize: win.px(15)
                                            font.weight: Font.Bold
                                            color: theme.colors.bright_foreground || theme.foreground
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignLeft
                                            text: qsTr("%Ln tracks", "", libraryRow.trackCount)
                                            elide: Text.ElideRight
                                            font.pixelSize: win.px(12)
                                            color: libraryRow.current ? theme.accent : win.secondary
                                        }
                                    }
                                    IconButton {
                                        visible: libraryRow.hasChildren
                                        glyph: "chevron"
                                        size: 16
                                        icon.color: win.secondary
                                        rotation: libraryRow.expanded ? 90 : (win.rightToLeft ? 180 : 0)
                                        Behavior on rotation { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                                        tip: libraryRow.expanded ? qsTr("Fold the libraries away") : qsTr("Show the libraries inside")
                                        onClicked: backend.toggleLibrary(libraryRow.index)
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

                // The selected library, or the search: its cover and name
                // over a blur of the cover, then its tracks.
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
                            Layout.preferredHeight: heroRow.implicitHeight + 46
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
                                source: backend.filter === "" ? backend.selectedArtUrl : ""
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
                                opacity: heroArt.status === Image.Ready && backend.filter === "" && backend.selectedArtUrl !== "" ? (theme.light ? 0.45 : 0.55) : 0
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
                                id: heroRow
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.leftMargin: 28
                                anchors.rightMargin: 24
                                anchors.bottomMargin: 18
                                spacing: 24

                                // The same picture, or initials, as the library has in the tree.
                                LibraryThumb {
                                    objectName: "libraryArt"
                                    Layout.preferredWidth: win.px(172)
                                    Layout.preferredHeight: win.px(172)
                                    Layout.alignment: Qt.AlignBottom
                                    visible: backend.filter === ""
                                    name: backend.view === 1 ? qsTr("Favorites") : backend.view === 2 ? qsTr("Recently played") : backend.selectedName
                                    glyph: backend.view === 1 ? "star" : backend.view === 2 ? "history" : ""
                                    fixedTint: backend.view === 0 ? "transparent" : theme.accent
                                    source: backend.selectedArtUrl
                                    radius: theme.radius
                                    pixelSize: win.px(60)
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
                                        text: backend.filter !== "" ? qsTr("Searching all of %1").arg(backend.libraryName)
                                            : backend.view !== 0 ? backend.libraryName
                                            : backend.selectedTrail.length > 0 ? backend.selectedTrail.join(win.rightToLeft ? "  ‹  " : "  ›  ")
                                            : qsTr("Library")
                                        font.pixelSize: win.px(12)
                                        font.bold: true
                                        font.letterSpacing: 0.6
                                        color: win.secondary
                                        elide: Text.ElideMiddle
                                    }
                                    Label {
                                        objectName: "libraryName"
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignLeft
                                        text: backend.filter !== "" ? "“" + backend.filter + "”"
                                            : backend.view === 1 ? qsTr("Favorites")
                                            : backend.view === 2 ? qsTr("Recently played")
                                            : backend.selectedName
                                        font.pixelSize: win.px(38)
                                        font.weight: Font.Black
                                        fontSizeMode: Text.HorizontalFit
                                        minimumPixelSize: win.px(22)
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
                                                  : qsTr("%Ln tracks", "", backend.view === 0 ? backend.selectedTotal : backend.tracks.count)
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
                                            visible: win.cardCount > 0
                                            text: "·"
                                            color: win.secondary
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignLeft
                                            visible: win.cardCount > 0
                                            text: win.onLibrary ? qsTr("%Ln sub-libraries", "", win.cardCount)
                                                                : qsTr("%Ln libraries", "", win.cardCount)
                                            color: win.secondary
                                            elide: Text.ElideRight
                                        }
                                        Item {
                                            Layout.fillWidth: true
                                            visible: win.cardCount === 0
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
                                                    size: win.px(18)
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
                                                    size: win.px(16)
                                                }
                                                Label {
                                                    text: shuffleAllButton.text
                                                    font: shuffleAllButton.font
                                                }
                                            }
                                        }
                                        IconButton {
                                            objectName: "favoriteLibrary"
                                            visible: win.onLibrary
                                            glyph: win.favoriteLibrary ? "star" : "star-outline"
                                            active: win.favoriteLibrary
                                            icon.color: win.favoriteLibrary ? theme.accent : win.secondary
                                            tip: win.favoriteLibrary ? qsTr("Remove from favorites (F)") : qsTr("Add to favorites (F)")
                                            onClicked: backend.toggleFavorite(backend.selectedPath)
                                        }
                                    }
                                }

                                IconButton {
                                    id: sortButton
                                    objectName: "sortButton"
                                    Layout.alignment: Qt.AlignBottom
                                    visible: backend.view !== 2
                                    glyph: "sort"
                                    icon.color: backend.sortOrder !== 0 ? theme.accent : theme.foreground
                                    tip: qsTr("Sort the tracks")
                                    onClicked: sortMenu.opened ? sortMenu.close() : sortMenu.popup(sortButton, 0, sortButton.height)

                                    Menu {
                                        id: sortMenu
                                        objectName: "sortMenu"
                                        Material.roundedScale: theme.radius
                                        // Exclusive, so picking the checked order again keeps it checked.
                                        ButtonGroup { id: sortGroup }
                                        MenuItem {
                                            text: qsTr("Album order")
                                            checkable: true
                                            ButtonGroup.group: sortGroup
                                            checked: backend.sortOrder === 0
                                            onTriggered: backend.sortOrder = 0
                                        }
                                        MenuItem {
                                            text: qsTr("Title")
                                            checkable: true
                                            ButtonGroup.group: sortGroup
                                            checked: backend.sortOrder === 1
                                            onTriggered: backend.sortOrder = 1
                                        }
                                        MenuItem {
                                            text: qsTr("Length")
                                            checkable: true
                                            ButtonGroup.group: sortGroup
                                            checked: backend.sortOrder === 2
                                            onTriggered: backend.sortOrder = 2
                                        }
                                        MenuItem {
                                            text: qsTr("Recently added")
                                            checkable: true
                                            ButtonGroup.group: sortGroup
                                            checked: backend.sortOrder === 3
                                            onTriggered: backend.sortOrder = 3
                                        }
                                    }
                                }
                                IconButton {
                                    Layout.alignment: Qt.AlignBottom
                                    glyph: "search"
                                    active: win.searching || backend.filter !== ""
                                    tip: qsTr("Search the whole library (/)")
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
                            placeholderText: qsTr("Search the whole library")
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

                                // The libraries inside, the favorite ones, or
                                // those played lately, as cards above the tracks.
                                header: Item {
                                    width: ListView.view.width
                                    height: win.cardCount > 0 ? cardsColumn.implicitHeight : 0
                                    visible: win.cardCount > 0
                                    // Cards that come in after the list has
                                    // settled would sit above the top, out of view.
                                    onHeightChanged: if (win.trackRow === 0) trackList.positionViewAtBeginning()

                                    Column {
                                        id: cardsColumn
                                        width: parent.width
                                        spacing: 12
                                        topPadding: 12
                                        bottomPadding: 4
                                        property bool showAll: false
                                        Connections {
                                            target: backend
                                            function onCardsChanged() { cardsColumn.showAll = false }
                                        }

                                        RowLayout {
                                            width: parent.width
                                            Label {
                                                Layout.fillWidth: true
                                                leftPadding: 8
                                                horizontalAlignment: Text.AlignLeft
                                                text: win.onLibrary ? qsTr("Libraries")
                                                    : backend.view === 1 ? qsTr("Favorite libraries")
                                                    : qsTr("Played lately")
                                                font.pixelSize: win.px(15)
                                                font.weight: Font.Bold
                                                color: theme.colors.bright_foreground || theme.foreground
                                            }
                                            Button {
                                                visible: win.cardCount > cardFlow.columns * 2
                                                flat: true
                                                focusPolicy: Qt.NoFocus
                                                Material.roundedScale: theme.radius
                                                text: cardsColumn.showAll ? qsTr("Show fewer") : qsTr("Show all %L1").arg(win.cardCount)
                                                onClicked: cardsColumn.showAll = !cardsColumn.showAll
                                            }
                                        }
                                        Flow {
                                            id: cardFlow
                                            objectName: "cards"
                                            width: parent.width
                                            spacing: 16
                                            readonly property int columns: Math.max(2, Math.floor((width + spacing) / (win.px(150) + spacing)))
                                            readonly property real cardWidth: Math.floor((width - spacing * (columns - 1)) / columns)

                                            Repeater {
                                                model: cardsColumn.showAll ? backend.cards : backend.cards.slice(0, cardFlow.columns * 2)
                                                delegate: LibraryCard {
                                                    required property var modelData
                                                    width: cardFlow.cardWidth
                                                    name: modelData.name
                                                    path: modelData.path
                                                    art: modelData.art
                                                    count: modelData.count
                                                    favorite: backend.favorites.indexOf(modelData.path) >= 0
                                                    onOpened: { win.pane = 1; backend.selectFolder(path) }
                                                    onPlayed: backend.playFolder(path, false)
                                                    onMenuRequested: actions.show("folder", -1, path, this)
                                                }
                                            }
                                        }
                                        Label {
                                            width: parent.width
                                            topPadding: 14
                                            leftPadding: 8
                                            visible: backend.tracks.count > 0
                                            horizontalAlignment: Text.AlignLeft
                                            text: qsTr("Tracks")
                                            font.pixelSize: win.px(15)
                                            font.weight: Font.Bold
                                            color: theme.colors.bright_foreground || theme.foreground
                                        }
                                    }
                                }

                                // Search results come in groups, by the folder they're in.
                                section.property: backend.filter !== "" ? "folder" : ""
                                section.criteria: ViewSection.FullString
                                section.delegate: Label {
                                    required property string section
                                    width: ListView.view.width
                                    horizontalAlignment: Text.AlignLeft
                                    topPadding: 14
                                    bottomPadding: 4
                                    leftPadding: 10
                                    text: section !== "" ? section : backend.libraryName
                                    font.pixelSize: win.px(12)
                                    font.bold: true
                                    color: win.secondary
                                    elide: Text.ElideMiddle
                                }

                                delegate: Item {
                                    id: trackItem
                                    required property int index
                                    required property string title
                                    required property string subtitle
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
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                        onClicked: mouse => {
                                            win.pane = 1
                                            win.trackRow = trackItem.index
                                            if (mouse.button === Qt.RightButton)
                                                actions.show("track", trackItem.index, trackItem.path, trackItem)
                                        }
                                        onDoubleClicked: mouse => {
                                            if (mouse.button === Qt.LeftButton)
                                                backend.playTrack(trackItem.index)
                                        }
                                    }
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 14
                                        spacing: 10

                                        // The number, the playing bars, or a play button under the pointer.
                                        Item {
                                            Layout.preferredWidth: win.px(40)
                                            Layout.fillHeight: true
                                            Label {
                                                anchors.centerIn: parent
                                                visible: !trackItem.nowPlaying && !trackHover.containsMouse
                                                text: win.count(trackItem.index + 1)
                                                color: win.secondary
                                                font.pixelSize: win.px(12)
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
                                                visible: trackItem.subtitle !== ""
                                                text: trackItem.subtitle
                                                elide: Text.ElideMiddle
                                                color: win.secondary
                                                font.pixelSize: win.px(12)
                                            }
                                        }
                                        IconButton {
                                            readonly property bool starred: backend.favorites.indexOf(trackItem.path) >= 0
                                            Layout.preferredWidth: 34
                                            opacity: starred || trackHover.containsMouse || hovered ? 1 : 0
                                            glyph: starred ? "star" : "star-outline"
                                            size: 16
                                            icon.color: starred ? theme.accent : win.secondary
                                            tip: starred ? qsTr("Remove from favorites (F)") : qsTr("Add to favorites (F)")
                                            onClicked: backend.toggleFavorite(trackItem.path)
                                        }
                                        Label {
                                            objectName: "duration:" + trackItem.title
                                            Layout.minimumWidth: win.px(44)
                                            horizontalAlignment: Text.AlignRight
                                            text: trackItem.duration >= 0 ? win.clock(trackItem.duration) : ""
                                            color: trackItem.nowPlaying ? theme.accent : win.secondary
                                            font.pixelSize: win.px(12)
                                        }
                                    }
                                }
                            }

                            // Every empty list says why it's empty.
                            ColumnLayout {
                                objectName: "empty"
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 48, 440)
                                visible: trackList.count === 0 && win.cardCount === 0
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
                                    font.pixelSize: win.px(22)
                                    font.bold: true
                                    text: backend.libraryPath === "" ? qsTr("Pick a folder of music")
                                        : backend.scanning && backend.libraries.count === 0 ? qsTr("Looking for music…")
                                        : backend.filter !== "" ? qsTr("Nothing matches “%1”").arg(backend.filter)
                                        : backend.view === 1 ? qsTr("No favorites yet")
                                        : backend.view === 2 ? qsTr("Nothing played yet")
                                        : qsTr("No audio files here")
                                }
                                Label {
                                    Layout.fillWidth: true
                                    visible: backend.view === 1 && backend.filter === "" && backend.libraryPath !== ""
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    color: win.secondary
                                    text: qsTr("Star a track or a library with F, or from its menu, and it shows up here.")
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

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    visible: win.showQueue
                    color: win.divider
                }

                // Up Next: what's playing, then what comes after it.
                Rectangle {
                    objectName: "upNext"
                    Layout.preferredWidth: win.px(320)
                    Layout.fillHeight: true
                    visible: win.showQueue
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
                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                text: qsTr("Up Next")
                                font.pixelSize: win.px(11)
                                font.bold: true
                                font.letterSpacing: 1.2
                                font.capitalization: Font.AllUppercase
                                color: win.secondary
                            }
                            Label {
                                text: backend.upNext.count > 1 ? win.count(backend.upNext.count - 1) : ""
                                font.pixelSize: win.px(11)
                                color: win.secondary
                            }
                            IconButton {
                                glyph: "close"
                                size: 16
                                icon.color: win.secondary
                                tip: qsTr("Close (U)")
                                onClicked: win.toggleQueue()
                            }
                        }

                        ListView {
                            id: queueList
                            objectName: "queue"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 2
                            model: backend.upNext
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: ScrollBar {}

                            section.property: "current"
                            section.delegate: Label {
                                required property string section
                                width: ListView.view.width
                                horizontalAlignment: Text.AlignLeft
                                topPadding: section === "true" ? 2 : 14
                                bottomPadding: 4
                                leftPadding: 10
                                text: section === "true" ? qsTr("Now playing") : qsTr("Next")
                                font.pixelSize: win.px(11)
                                font.bold: true
                                color: win.secondary
                            }

                            delegate: Item {
                                id: queueItem
                                required property int index
                                required property string title
                                required property string subtitle
                                required property string path
                                required property real duration
                                required property bool current
                                readonly property bool selected: index === win.queueRow
                                readonly property bool focused: selected && win.pane === 2

                                width: ListView.view.width
                                height: win.px(48)

                                Rectangle {
                                    anchors.fill: parent
                                    radius: win.small
                                    color: queueItem.focused ? win.selection
                                         : queueHover.containsMouse ? win.hover : "transparent"
                                }
                                MouseArea {
                                    id: queueHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: mouse => {
                                        win.pane = 2
                                        win.queueRow = queueItem.index
                                        if (mouse.button === Qt.RightButton)
                                            actions.show("queue", queueItem.index, queueItem.path, queueItem)
                                    }
                                    onDoubleClicked: mouse => {
                                        if (mouse.button === Qt.LeftButton)
                                            backend.playFromQueue(queueItem.index)
                                    }
                                }
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 4
                                    spacing: 8

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Label {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignLeft
                                            text: queueItem.title
                                            elide: Text.ElideRight
                                            color: queueItem.current ? theme.accent : theme.foreground
                                            font.weight: queueItem.current ? Font.DemiBold : Font.Normal
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignLeft
                                            text: queueItem.subtitle
                                            elide: Text.ElideRight
                                            color: win.secondary
                                            font.pixelSize: win.px(12)
                                        }
                                    }
                                    Label {
                                        visible: !queueHover.containsMouse || queueItem.current
                                        text: queueItem.duration >= 0 ? win.clock(queueItem.duration) : ""
                                        color: win.secondary
                                        font.pixelSize: win.px(12)
                                    }
                                    IconButton {
                                        visible: queueHover.containsMouse && !queueItem.current
                                        glyph: "close"
                                        size: 16
                                        icon.color: win.secondary
                                        tip: qsTr("Remove from the queue (Delete)")
                                        onClicked: backend.removeFromQueue(queueItem.index)
                                    }
                                }
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            Layout.margins: 10
                            visible: backend.upNext.count <= 1
                            horizontalAlignment: Text.AlignLeft
                            wrapMode: Text.Wrap
                            color: win.secondary
                            text: qsTr("Nothing after this. A adds the selected track or library to the queue, Shift+A plays it next.")
                        }
                    }
                }
            }

            // What's playing: its cover and name, the controls in the middle,
            // and the rest, over a faint blur of the cover.
            Rectangle {
                objectName: "nowPlayingBar"
                Layout.fillWidth: true
                Layout.preferredHeight: win.barHeight
                color: win.sidebar
                clip: true

                BlurredArt {
                    anchors.fill: parent
                    source: backend.artUrl
                    strength: theme.light ? 0.18 : 0.22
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
                    anchors.rightMargin: 16
                    spacing: 16
                    readonly property real side: (width - 32) * 0.3
                    // The buttons on the right keep their room in a narrow
                    // window, and the track's name gives it up.
                    readonly property real rightSide: Math.max(side, 292)
                    readonly property real leftSide: Math.max(140, side * 2 - rightSide)

                    // The track; clicking it goes to it in the library.
                    RowLayout {
                        Layout.preferredWidth: bar.leftSide
                        Layout.maximumWidth: bar.leftSide
                        spacing: 14

                        CoverArt {
                            objectName: "nowPlayingArt"
                            Layout.preferredWidth: win.barHeight - 28
                            Layout.preferredHeight: win.barHeight - 28
                            source: backend.artUrl
                            radius: win.small
                            visible: backend.currentPath !== ""
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: { win.pane = 1; backend.revealCurrent() }
                            }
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
                                font.underline: titleHover.containsMouse && backend.currentPath !== ""
                                elide: Text.ElideRight
                                MouseArea {
                                    id: titleHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: backend.currentPath !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: { win.pane = 1; backend.revealCurrent() }
                                }
                                ToolTip.visible: titleHover.containsMouse && backend.currentPath !== ""
                                ToolTip.delay: 600
                                ToolTip.text: qsTr("Show in the library (L)")
                            }
                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                visible: text !== ""
                                text: [backend.currentArtist, backend.currentAlbum].filter(s => s !== "").join(" — ")
                                color: win.secondary
                                font.pixelSize: win.px(12)
                                elide: Text.ElideRight
                            }
                        }
                    }

                    // Takes all the room the sides leave, however wide the
                    // window: a layout's own maximum would otherwise cap it at
                    // its seek bar's, leaving a gap at the end of the bar and
                    // the controls off center.
                    Transport {
                        Layout.fillWidth: true
                        Layout.maximumWidth: Number.POSITIVE_INFINITY
                    }

                    // Sleep, leveling, speed and the passage; the queue, the mini
                    // player, full screen, and the volume. In a narrow bar the
                    // first four fold into a menu.
                    RowLayout {
                        id: extras
                        Layout.preferredWidth: bar.rightSide
                        Layout.maximumWidth: bar.rightSide
                        spacing: 2
                        readonly property bool folded: bar.rightSide < 430
                        // Something in the menu is on.
                        readonly property bool busy: backend.sleepMinutes !== 0 || backend.replayGain !== 0
                                                     || backend.speed !== 1 || backend.loopStart >= 0

                        Item { Layout.fillWidth: true }
                        Label {
                            objectName: "sleepLabel"
                            visible: backend.sleepMinutes !== 0
                            text: backend.sleepMinutes < 0 ? qsTr("End of track") : win.timeOfDay(backend.sleepEndsAt)
                            color: theme.accent
                            font.pixelSize: win.px(11)
                            font.bold: true
                        }
                        IconButton {
                            objectName: "sleepButton"
                            visible: !extras.folded
                            Layout.preferredWidth: 38
                            glyph: "sleep"
                            size: 17
                            icon.color: backend.sleepMinutes !== 0 ? theme.accent : win.secondary
                            tip: win.sleepTip()
                            onClicked: backend.cycleSleep()
                        }
                        IconButton {
                            objectName: "gainButton"
                            visible: !extras.folded
                            Layout.preferredWidth: 38
                            glyph: "gain"
                            size: 17
                            icon.color: backend.replayGain !== 0 ? theme.accent : win.secondary
                            tip: win.gainTip()
                            onClicked: backend.cycleReplayGain()
                        }
                        ToolButton {
                            objectName: "speedButton"
                            visible: !extras.folded
                            Layout.preferredWidth: Math.max(38, implicitWidth)
                            focusPolicy: Qt.NoFocus
                            text: win.speedText(backend.speed)
                            font.pixelSize: win.px(12)
                            font.bold: backend.speed !== 1
                            font.features: { "tnum": 1 }
                            Material.foreground: backend.speed !== 1 ? theme.accent : win.secondary
                            Material.roundedScale: theme.radius
                            ToolTip.visible: hovered
                            ToolTip.delay: 600
                            ToolTip.text: win.speedTip()
                            onClicked: backend.cycleSpeed()
                        }
                        IconButton {
                            objectName: "loopButton"
                            visible: !extras.folded
                            Layout.preferredWidth: 38
                            glyph: "loop"
                            size: 18
                            icon.color: backend.loopStart >= 0 ? theme.accent : win.secondary
                            tip: win.loopTip()
                            onClicked: backend.markLoop()
                        }
                        IconButton {
                            objectName: "moreButton"
                            visible: extras.folded
                            Layout.preferredWidth: 38
                            glyph: "more"
                            size: 18
                            icon.color: extras.busy ? theme.accent : win.secondary
                            tip: qsTr("Sleep timer, leveling, speed and passages")
                            onClicked: more.open()

                            Menu {
                                id: more
                                objectName: "moreMenu"
                                y: -height
                                Material.roundedScale: theme.radius

                                MenuItem {
                                    text: win.sleepTip()
                                    onTriggered: backend.cycleSleep()
                                }
                                MenuItem {
                                    text: win.gainTip()
                                    onTriggered: backend.cycleReplayGain()
                                }
                                MenuItem {
                                    text: win.speedTip()
                                    onTriggered: backend.cycleSpeed()
                                }
                                MenuItem {
                                    text: win.loopTip()
                                    onTriggered: backend.markLoop()
                                }
                                MenuItem {
                                    text: win.timesTip()
                                    onTriggered: backend.cycleRepeatTimes()
                                }
                            }
                        }
                        IconButton {
                            objectName: "queueButton"
                            Layout.preferredWidth: 38
                            glyph: "queue"
                            size: 18
                            icon.color: win.showQueue ? theme.accent : win.secondary
                            tip: qsTr("Up Next (U)")
                            onClicked: win.toggleQueue()
                        }
                        IconButton {
                            Layout.preferredWidth: 38
                            glyph: "mini"
                            size: 17
                            icon.color: win.secondary
                            tip: qsTr("Mini player (Ctrl+M)")
                            onClicked: win.toggleMini()
                        }
                        IconButton {
                            objectName: "cinemaButton"
                            Layout.preferredWidth: 38
                            glyph: "fullscreen"
                            size: 19
                            icon.color: win.secondary
                            tip: qsTr("Full screen (F11)")
                            onClicked: win.openCinema()
                        }
                        IconButton {
                            Layout.preferredWidth: 38
                            Layout.leftMargin: 4
                            glyph: backend.muted || backend.volume === 0 ? "mute" : "volume"
                            size: 18
                            icon.color: win.secondary
                            tip: qsTr("Mute (M)")
                            onClicked: backend.muted = !backend.muted
                        }
                        // The slider gives way first when the bar is narrow.
                        SeekBar {
                            objectName: "volume"
                            Layout.fillWidth: true
                            Layout.minimumWidth: 44
                            Layout.maximumWidth: 110
                            from: 0
                            to: 1
                            value: backend.muted ? 0 : backend.volume
                            onMoved: backend.volume = value
                        }
                    }
                }
            }
        }

        // The mini player: the cover, the track, and the controls, alone.
        Rectangle {
            objectName: "miniPlayer"
            anchors.fill: parent
            visible: win.mini
            color: win.sidebar
            clip: true

            BlurredArt {
                anchors.fill: parent
                source: backend.artUrl
                strength: theme.light ? 0.3 : 0.4
            }

            RowLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 14

                CoverArt {
                    Layout.preferredWidth: Math.min(parent.height, win.px(120))
                    Layout.preferredHeight: Math.min(parent.height, win.px(120))
                    source: backend.artUrl
                    radius: win.small
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 2

                    RowLayout {
                        Layout.fillWidth: true
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                text: backend.currentPath !== "" ? backend.currentTitle : qsTr("Nothing playing")
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                visible: text !== ""
                                text: [backend.currentArtist, backend.currentAlbum].filter(s => s !== "").join(" — ")
                                color: win.secondary
                                font.pixelSize: win.px(12)
                                elide: Text.ElideRight
                            }
                        }
                        IconButton {
                            Layout.alignment: Qt.AlignTop
                            glyph: "expand"
                            size: 16
                            icon.color: win.secondary
                            tip: qsTr("Full window (Ctrl+M)")
                            onClicked: win.toggleMini()
                        }
                    }
                    Item { Layout.fillHeight: true }
                    Transport {
                        Layout.fillWidth: true
                        compact: true
                    }
                }
            }
        }

        Cinema {
            id: cinemaView
            objectName: "cinema"
            anchors.fill: parent
            shown: win.cinema
            sleepTip: win.sleepTip()
            sleepLabel: backend.sleepMinutes < 0 ? qsTr("End of track") : win.timeOfDay(backend.sleepEndsAt)
            gainTip: win.gainTip()
            speedText: win.speedText(backend.speed)
            speedTip: win.speedTip()
            loopTip: win.loopTip()
            onCloseRequested: win.closeCinema()
        }

        // A brief note for things done that show nowhere else.
        Rectangle {
            id: toast
            objectName: "toast"
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: win.cinema ? win.px(96) : (win.mini ? 0 : win.barHeight) + 16
            width: Math.min(toastLabel.implicitWidth + 32, parent.width - 32)
            height: toastLabel.implicitHeight + 18
            radius: Math.min(theme.radius, height / 2)
            color: theme.colors.bright_foreground || theme.foreground
            opacity: 0
            visible: opacity > 0
            property alias text: toastLabel.text

            function show(text) {
                if (text === "")
                    return
                toastLabel.text = text
                opacity = 1
                toastTimer.restart()
            }

            Behavior on opacity { NumberAnimation { duration: 180 } }
            Timer {
                id: toastTimer
                interval: 2200
                onTriggered: toast.opacity = 0
            }
            Label {
                id: toastLabel
                anchors.centerIn: parent
                width: Math.min(implicitWidth, toast.parent.width - 64)
                elide: Text.ElideRight
                color: theme.background
                font.weight: Font.DemiBold
            }
        }
    }

    // Actions on a library, a track, or a queued track: by right-click, or
    // the Menu key on the row the keyboard is on.
    Menu {
        id: actions
        objectName: "actions"
        property string kind
        property int row: -1
        property string path

        function show(kind, row, path, near) {
            actions.kind = kind
            actions.row = row
            actions.path = path !== "" ? path
                         : kind === "library" ? (near ? near.path : "")
                         : near ? near.path : ""
            if (near)
                popup(near, near.width / 3, near.height / 2)
            else
                popup()
        }

        Material.roundedScale: theme.radius

        MenuItem {
            text: qsTr("Play")
            onTriggered: actions.kind === "library" || actions.kind === "folder" ? backend.playFolder(actions.path, false)
                       : actions.kind === "track" ? backend.playTrack(actions.row)
                       : backend.playFromQueue(actions.row)
        }
        MenuItem {
            text: qsTr("Shuffle")
            visible: actions.kind === "library" || actions.kind === "folder"
            height: visible ? implicitHeight : 0
            onTriggered: backend.playFolder(actions.path, true)
        }
        MenuItem {
            text: qsTr("Play next")
            visible: actions.kind !== "queue"
            height: visible ? implicitHeight : 0
            onTriggered: actions.kind === "library" || actions.kind === "folder" ? backend.queueFolder(actions.path, true) : backend.queueTrack(actions.row, true)
        }
        MenuItem {
            text: qsTr("Add to queue")
            visible: actions.kind !== "queue"
            height: visible ? implicitHeight : 0
            onTriggered: actions.kind === "library" || actions.kind === "folder" ? backend.queueFolder(actions.path, false) : backend.queueTrack(actions.row, false)
        }
        MenuItem {
            text: qsTr("Remove from the queue")
            visible: actions.kind === "queue" && actions.row > 0
            height: visible ? implicitHeight : 0
            onTriggered: backend.removeFromQueue(actions.row)
        }
        MenuItem {
            readonly property bool starred: backend.favorites.indexOf(actions.path) >= 0
            text: starred ? qsTr("Remove from favorites") : qsTr("Add to favorites")
            onTriggered: backend.toggleFavorite(actions.path)
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Show in the library")
            visible: actions.kind !== "library"
            height: visible ? implicitHeight : 0
            onTriggered: {
                win.pane = 1
                if (actions.kind === "folder")
                    backend.selectFolder(actions.path)
                else
                    backend.revealPath(actions.path)
            }
        }
        MenuItem {
            text: actions.kind === "library" || actions.kind === "folder" ? qsTr("Open the folder") : qsTr("Show in the file manager")
            onTriggered: backend.showInFolder(actions.path)
        }
        MenuItem {
            text: qsTr("Copy the path")
            onTriggered: backend.copyPath(actions.path)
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
            spacing: 10
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Shortcuts")
                font.pixelSize: win.px(20)
                font.bold: true
            }

            GridLayout {
                columns: 4
                columnSpacing: 16
                rowSpacing: 7

                Repeater {
                    model: [
                        { keys: "Space", action: qsTr("Play or pause") },
                        { keys: "Enter", action: qsTr("Play the selected track, or the whole library") },
                        { keys: "N / P", action: qsTr("Next or previous track") },
                        { keys: "← / →", action: qsTr("Seek 5 seconds, or fold the library tree") },
                        { keys: "Shift ← / →", action: qsTr("Seek 30 seconds") },
                        { keys: "↑ / ↓", action: qsTr("Move through the list") },
                        { keys: "Tab", action: qsTr("Move between the libraries, tracks and Up Next") },
                        { keys: "/", action: qsTr("Search the whole library") },
                        { keys: "L", action: qsTr("Show the playing track in the library") },
                        { keys: "U", action: qsTr("Show or hide Up Next") },
                        { keys: "A", action: qsTr("Add to the queue") },
                        { keys: "Shift A", action: qsTr("Play next") },
                        { keys: "Delete", action: qsTr("Remove from Up Next") },
                        { keys: "F", action: qsTr("Add to favorites, or remove") },
                        { keys: "Shift F", action: qsTr("Show the favorites") },
                        { keys: "H", action: qsTr("Show what played lately") },
                        { keys: "Menu", action: qsTr("More actions for the selected row") },
                        { keys: "S", action: qsTr("Shuffle") },
                        { keys: "R", action: qsTr("Repeat off, the library, or this track") },
                        { keys: "Shift R", action: qsTr("How many times a track or passage repeats") },
                        { keys: "B", action: qsTr("Repeat a passage: where it starts, where it ends, let go") },
                        { keys: "[ / ]", action: qsTr("Slower or faster") },
                        { keys: "G", action: qsTr("Volume leveling: off, by track, or by album") },
                        { keys: "T", action: qsTr("Sleep timer") },
                        { keys: "+ / −", action: qsTr("Volume up or down") },
                        { keys: "M", action: qsTr("Mute") },
                        { keys: "Ctrl M", action: qsTr("Mini player") },
                        { keys: "F11", action: qsTr("Full screen: only what's playing") },
                        { keys: "O", action: qsTr("Choose the library folder") },
                        { keys: "F5", action: qsTr("Look for new music") },
                        { keys: "?", action: qsTr("Show or hide the shortcuts") },
                        { keys: "Q", action: qsTr("Quit") }
                    ]
                    delegate: RowLayout {
                        required property var modelData
                        Layout.columnSpan: 2
                        spacing: 14

                        // Each key in a small keycap.
                        Item {
                            Layout.preferredWidth: win.px(84)
                            Layout.preferredHeight: keyLabel.implicitHeight + 8
                            Rectangle {
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                width: keyLabel.implicitWidth + 14
                                height: parent.height
                                radius: win.small
                                color: Qt.alpha(theme.foreground, 0.07)
                                border.color: Qt.alpha(theme.foreground, 0.12)
                                Label {
                                    id: keyLabel
                                    anchors.centerIn: parent
                                    text: modelData.keys
                                    color: theme.accent
                                    font.pixelSize: win.px(12)
                                    font.bold: true
                                }
                            }
                        }
                        Label {
                            Layout.preferredWidth: win.px(250)
                            horizontalAlignment: Text.AlignLeft
                            text: modelData.action
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }
}
