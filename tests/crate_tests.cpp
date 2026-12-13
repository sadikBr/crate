#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDir>
#include <QImage>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QtTest>

#include <cmath>

#include "backend.h"
#include "embeddedcovers.h"
#include "folderpicker.h"
#include "textsize.h"
#include "trackinfo.h"
#include "library.h"
#include "mpris.h"
#include "playqueue.h"
#include "queuemodel.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

// A library with what a real one has: albums in folders, a disc inside an
// album, art beside the music, a folder with no music, and hidden files.
QString makeLibrary(const QString &root) {
    QDir dir(root);
    dir.mkpath("Music/Album B/Disc 2");
    dir.mkpath("Music/Artwork");
    dir.mkpath("Music/.hidden");
    dir.mkpath("Music/album a");
    for (const char *file : {"Music/loose.mp3", "Music/cover.jpg", "Music/Album B/10 Ten.flac",
                             "Music/Album B/2 Two.flac", "Music/Album B/1 One.OGG", "Music/Album B/Disc 2/1 Deep.mp3",
                             "Music/Artwork/front.png", "Music/.hidden/secret.mp3", "Music/.dot.mp3",
                             "Music/album a/Song.opus"})
        write(dir.filePath(file), "x");
    // The pictures are real ones, so the window can show them.
    for (const char *picture : {"Music/cover.jpg", "Music/Artwork/front.png"}) {
        QImage image(8, 8, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        image.save(dir.filePath(picture));
    }
    return dir.filePath("Music");
}

// An ffprobe that answers with "<track>.json" beside a track, or with the
// length in "<track>.len", fails for any other, and counts its calls.
QString fakeProbe(const QString &directory) {
    const QString command = directory + "/ffprobe";
    if (!QFile::exists(command)) {
        write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/probes'\nfor f; do :; done\n"
                       "if [ -f \"$f.json\" ]; then cat \"$f.json\"; exit; fi\n"
                       "[ -f \"$f.len\" ] || exit 1\n"
                       "printf '{\"format\":{\"duration\":\"%s\"}}' \"$(cat \"$f.len\")\"\n");
        QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    return command;
}

// An ffmpeg that gives "<track>.pic" as the track's embedded picture, fails
// for a track without one, and counts its calls.
QString fakeFfmpeg(const QString &directory) {
    const QString command = directory + "/ffmpeg";
    if (!QFile::exists(command)) {
        write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/pictures'\n"
                       "while [ \"$1\" != -i ]; do shift; done; in=\"$2\"\nfor out; do :; done\n"
                       "[ -f \"$in.pic\" ] || exit 1\ncp \"$in.pic\" \"$out\"\n");
        QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    return command;
}

class FakePicker : public FolderPicker {
public:
    using FolderPicker::FolderPicker;
    void chooseFolder(const QString &) override { ++asked; }
    int asked = 0;
};

QStringList names(const QStringList &paths) {
    QStringList found;
    for (const QString &path : paths)
        found << QFileInfo(path).fileName();
    return found;
}

} // namespace

class CrateTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void scanFindsEveryLibrary() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        QStringList folders;
        const LibraryTree tree = Library::scan(root, &folders);

        QCOMPARE(tree.size(), 4);
        QCOMPARE(tree[0].name, QString("Music"));
        QCOMPARE(tree[0].total, 6);
        QCOMPARE(names(tree[0].files), QStringList{"loose.mp3"});
        // Natural order, case aside; Artwork has no music and is left out.
        QStringList children;
        for (const int child : tree[0].children)
            children << tree[child].name;
        QCOMPARE(children, (QStringList{"album a", "Album B"}));

        const int albumB = tree[0].children[1];
        QCOMPARE(tree[albumB].depth, 1);
        QCOMPARE(tree[albumB].total, 4);
        QCOMPARE(names(tree[albumB].files), (QStringList{"1 One.OGG", "2 Two.flac", "10 Ten.flac"}));
        // A library plays its own tracks, then each sub-library's.
        QCOMPARE(names(Library::tracks(tree, albumB)),
                 (QStringList{"1 One.OGG", "2 Two.flac", "10 Ten.flac", "1 Deep.mp3"}));
        QCOMPARE(names(Library::tracks(tree, 0)),
                 (QStringList{"loose.mp3", "Song.opus", "1 One.OGG", "2 Two.flac", "10 Ten.flac", "1 Deep.mp3"}));
        // The watcher sees the folder with no music too.
        QVERIFY(folders.contains(root + "/Artwork"));
        QVERIFY(!folders.contains(root + "/.hidden"));
    }

    void namesSortInNaturalOrder() {
        QStringList names{"10 Ten", "2 Two", "b", "A", "002 Al-Baqarah", "1 One", "١٠ عشرة", "٢ اثنان", "Track 9", "track 10"};
        std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) { return Library::naturalCompare(a, b) < 0; });
        QCOMPARE(names, QStringList({"1 One", "002 Al-Baqarah", "2 Two", "٢ اثنان", "10 Ten", "١٠ عشرة", "A", "b", "Track 9",
                                     "track 10"}));
        QCOMPARE(Library::naturalCompare("Song", "song"), -Library::naturalCompare("song", "Song"));
        QVERIFY(Library::naturalCompare("Song", "song") != 0);
    }

    void scanOfAMissingFolderIsEmpty() {
        QTemporaryDir dir;
        QVERIFY(Library::scan(dir.filePath("nope")).isEmpty());
        // A folder with no audio is still a library, just an empty one.
        const LibraryTree empty = Library::scan(dir.path());
        QCOMPARE(empty.size(), 1);
        QCOMPARE(empty[0].total, 0);
    }

    void scanSurvivesASymlinkLoop() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        QVERIFY(QFile::link(root, root + "/Album B/loop"));
        const LibraryTree tree = Library::scan(root);
        QCOMPARE(tree[0].total, 6);
    }

    void artIsFoundBesideTheMusic() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        auto picture = [&](const QString &path) {
            QImage image(4, 4, QImage::Format_RGB32);
            image.fill(Qt::red);
            return image.save(root + "/" + path);
        };
        // The library's own cover.jpg, chosen over any other image.
        QVERIFY(picture("back.png"));
        QCOMPARE(QFileInfo(Library::folderArt(root)).fileName(), QString("cover.jpg"));
        // No picture at all: none.
        QVERIFY(Library::folderArt(root + "/album a").isEmpty());
        // A picture in an Artwork folder counts, and a preferred name beats
        // one that merely sorts first.
        QVERIFY(QDir(root).mkpath("Album B/Scans"));
        QVERIFY(picture("Album B/Scans/back.jpg"));
        QVERIFY(picture("Album B/Scans/Front.jpg"));
        QCOMPARE(QFileInfo(Library::folderArt(root + "/Album B")).fileName(), QString("Front.jpg"));
        // A disc folder takes its album's cover, but never one from outside
        // the library.
        QCOMPARE(QFileInfo(Library::trackArt(root + "/Album B/Disc 2/1 Deep.mp3", root)).fileName(), QString("Front.jpg"));
        QVERIFY(Library::trackArt(root + "/album a/Song.opus", root + "/album a").isEmpty());
        QVERIFY(picture("Album B/Disc 2/folder.png"));
        QCOMPARE(QFileInfo(Library::trackArt(root + "/Album B/Disc 2/1 Deep.mp3", root)).fileName(), QString("folder.png"));

        // A library with none of its own shows its first sub-library's.
        const LibraryTree tree = Library::scan(root);
        QCOMPARE(QFileInfo(Library::libraryArt(tree, 1)).fileName(), QString());
        QFile::remove(root + "/cover.jpg");
        QFile::remove(root + "/back.png");
        // The root has no cover beside its music, but one in Artwork.
        QCOMPARE(QFileInfo(Library::libraryArt(tree, 0)).fileName(), QString("front.png"));
        QFile::remove(root + "/Artwork/front.png");
        QCOMPARE(QFileInfo(Library::libraryArt(tree, 0)).fileName(), QString("Front.jpg"));
    }

    void backendShowsTheArt() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(root);
        QTRY_VERIFY(!backend.scanning());
        QCOMPARE(backend.selectedArtUrl(), QUrl::fromLocalFile(root + "/cover.jpg").toString());
        QVERIFY(backend.artUrl().isEmpty());
        backend.playTrack(0);
        QCOMPARE(backend.artUrl(), QUrl::fromLocalFile(root + "/cover.jpg").toString());
        backend.selectLibrary(1);
        QVERIFY(backend.selectedArtUrl().isEmpty());
        backend.playTrack(0);
        QVERIFY(backend.artUrl().isEmpty());
    }

    void libraryModelFolds() {
        QTemporaryDir dir;
        LibraryModel model;
        model.setTree(Library::scan(makeLibrary(dir.path())));
        // The root starts open, its sub-libraries closed.
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(model.data(model.index(2), LibraryModel::NameRole).toString(), QString("Album B"));
        QVERIFY(model.hasChildrenAt(2));
        QVERIFY(!model.hasChildrenAt(1));

        QVERIFY(model.expand(2));
        QCOMPARE(model.rowCount(), 4);
        QCOMPARE(model.data(model.index(3), LibraryModel::NameRole).toString(), QString("Disc 2"));
        QCOMPARE(model.data(model.index(3), LibraryModel::DepthRole).toInt(), 2);
        QCOMPARE(model.parentRow(3), 2);
        QCOMPARE(model.parentRow(0), -1);

        // Closing the root hides everything below it, and opening it again
        // brings back what was open.
        QVERIFY(model.collapse(0));
        QCOMPARE(model.rowCount(), 1);
        QVERIFY(model.expand(0));
        QCOMPARE(model.rowCount(), 4);

        // A rescan keeps what was open.
        model.setTree(model.tree(), model.expandedPaths());
        QCOMPARE(model.rowCount(), 4);
        QVERIFY(!model.expand(3));
    }

    void trackModelFilters() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        const LibraryTree tree = Library::scan(root);
        TrackModel model;
        model.setTracks(root, Library::tracks(tree, 0));
        QCOMPARE(model.rowCount(), 6);
        QCOMPARE(model.data(model.index(0), TrackModel::FolderRole).toString(), QString());
        QCOMPARE(model.data(model.index(5), TrackModel::FolderRole).toString(), QString("Album B/Disc 2"));
        QCOMPARE(model.data(model.index(5), TrackModel::TitleRole).toString(), QString("1 Deep"));

        // Every word has to match, in the name or the folders above it.
        model.setFilter("album b two");
        QCOMPARE(names(model.visiblePaths()), QStringList{"2 Two.flac"});
        model.setFilter("DISC");
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.rowOfPath(root + "/Album B/Disc 2/1 Deep.mp3"), 0);
        model.setFilter("");
        QCOMPARE(model.rowCount(), 6);
    }

    void queuePlaysInOrderAndWraps() {
        PlayQueue queue;
        QVERIFY(!queue.next(true));
        queue.set({"a", "b", "c"}, 1, false);
        QCOMPARE(queue.current(), QString("b"));
        QVERIFY(queue.next(false));
        QCOMPARE(queue.current(), QString("c"));
        QVERIFY(!queue.next(false));
        QCOMPARE(queue.current(), QString("c"));
        QVERIFY(queue.next(true));
        QCOMPARE(queue.current(), QString("a"));
        QVERIFY(!queue.previous(false));
        QVERIFY(queue.previous(true));
        QCOMPARE(queue.current(), QString("c"));
    }

    void queueShufflesAroundThePlayingTrack() {
        QStringList tracks;
        for (int i = 0; i < 50; ++i)
            tracks << QString::number(i);
        PlayQueue queue;
        queue.set(tracks, 7, true);
        QCOMPARE(queue.current(), QString("7"));
        QCOMPARE(queue.position(), 0);
        QStringList order = queue.order();
        QVERIFY(order != tracks);
        order.sort();
        QStringList sorted = tracks;
        sorted.sort();
        QCOMPARE(order, sorted);

        // Turning shuffle off carries on from the playing track, in order.
        queue.next(false);
        const QString playing = queue.current();
        queue.setShuffle(false);
        QCOMPARE(queue.current(), playing);
        QCOMPARE(queue.order(), tracks);
        QVERIFY(queue.next(true));
        QCOMPARE(queue.current(), QString::number(playing.toInt() + 1 < 50 ? playing.toInt() + 1 : 0));
    }

    void queueTakesTracksToPlayNextAndLater() {
        PlayQueue queue;
        queue.set({"a", "b", "c"}, 0, false);
        queue.playNext("x");
        queue.append("y");
        QCOMPARE(queue.order(), QStringList({"a", "x", "b", "c", "y"}));
        QCOMPARE(queue.peekNext(false), QString("x"));
        // The playing track stays; another goes.
        QVERIFY(!queue.remove(0));
        QVERIFY(queue.remove(2));
        QCOMPARE(queue.order(), QStringList({"a", "x", "c", "y"}));
        QVERIFY(queue.jump(3));
        QCOMPARE(queue.current(), QString("y"));
        QCOMPARE(queue.peekNext(false), QString());
        QCOMPARE(queue.peekNext(true), QString("a"));
        // An empty queue takes a track as its first.
        PlayQueue empty;
        empty.append("z");
        QCOMPARE(empty.current(), QString("z"));
    }

    void queueTakesInMusicThatArrivesInItsLibrary() {
        PlayQueue queue;
        queue.set({"b", "d", "f"}, 1, false, "album");
        QVERIFY(queue.remove(2));
        // New tracks go where the library's order puts them, before the
        // playing one too; one taken out of the queue stays out.
        QCOMPARE(queue.addArrivals({"a", "b", "c", "d", "e", "f"}, false), 3);
        QCOMPARE(queue.order(), QStringList({"a", "b", "c", "d", "e"}));
        QCOMPARE(queue.current(), QString("d"));
        QCOMPARE(queue.position(), 3);
        QCOMPARE(queue.addArrivals({"a", "b", "c", "d", "e", "f"}, false), 0);

        // While shuffling, they come somewhere after the playing track, and
        // back in order when shuffle goes off.
        PlayQueue shuffled;
        shuffled.set({"b", "d"}, 0, true, "album");
        const QString playing = shuffled.current();
        QCOMPARE(shuffled.addArrivals({"a", "b", "c", "d"}, true), 2);
        QCOMPARE(shuffled.position(), 0);
        QCOMPARE(shuffled.current(), playing);
        QCOMPARE(shuffled.size(), 4);
        shuffled.setShuffle(false);
        QCOMPARE(shuffled.order(), QStringList({"a", "b", "c", "d"}));

        // A queue from no library takes nothing in.
        PlayQueue search;
        search.set({"b"}, 0, false);
        QCOMPARE(search.addArrivals({"a", "b"}, false), 0);
    }

    void tagsAreReadFromFfprobe() {
        const TrackTags tags = TrackTags::fromProbe(QByteArray(R"({
            "format": {"duration": "200.5", "tags": {"TITLE": "Signal", "artist": "Aurora Lane",
                       "album": "Lights", "track": "3/12", "disc": "2/2",
                       "REPLAYGAIN_TRACK_GAIN": "-6.54 dB", "replaygain_album_gain": "+1.5 dB"}},
            "streams": [{"tags": {}}]})"));
        QCOMPARE(tags.duration, 200500);
        QCOMPARE(tags.title, QString("Signal"));
        QCOMPARE(tags.artist, QString("Aurora Lane"));
        QCOMPARE(tags.album, QString("Lights"));
        QCOMPARE(tags.track, 3);
        QCOMPARE(tags.disc, 2);
        QCOMPARE(tags.trackGain, -6.54);
        QCOMPARE(tags.albumGain, 1.5);

        // Opus keeps its tags on the stream, and its gain as R128, in 1/256 dB
        // against -23 LUFS rather than ReplayGain's -18.
        const TrackTags opus = TrackTags::fromProbe(QByteArray(R"({
            "format": {"duration": "10"},
            "streams": [{"tags": {"TITLE": "Quiet", "R128_TRACK_GAIN": "-512"}}]})"));
        QCOMPARE(opus.title, QString("Quiet"));
        QCOMPARE(opus.trackGain, 3.0);
        QVERIFY(std::isnan(opus.albumGain));
    }

    void backendShowsTagsAndAlbumOrder() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        // Tagged numbers put the album in an order its file names don't.
        QVERIFY(write(root + "/Album B/10 Ten.flac.json",
                      R"({"format":{"duration":"60","tags":{"title":"Opening","artist":"Aurora Lane","track":"1"}}})"));
        QVERIFY(write(root + "/Album B/1 One.OGG.json",
                      R"({"format":{"duration":"60","tags":{"title":"Middle","track":"2"}}})"));
        QVERIFY(write(root + "/Album B/2 Two.flac.json",
                      R"({"format":{"duration":"60","tags":{"title":"Closing","track":"3","REPLAYGAIN_TRACK_GAIN":"-6.0206 dB"}}})"));
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(root);
        QTRY_VERIFY(!backend.scanning());
        backend.selectLibrary(2);
        QTRY_VERIFY(!backend.info()->busy());
        TrackModel *tracks = backend.tracks();
        QCOMPARE(tracks->data(tracks->index(0), TrackModel::TitleRole).toString(), QString("Opening"));
        QVERIFY(tracks->data(tracks->index(0), TrackModel::SubtitleRole).toString().contains("Aurora Lane"));

        // The order is settled the next time the library shows.
        backend.selectLibrary(1);
        backend.selectLibrary(2);
        QCOMPARE(tracks->data(tracks->index(0), TrackModel::TitleRole).toString(), QString("Opening"));
        QCOMPARE(tracks->data(tracks->index(1), TrackModel::TitleRole).toString(), QString("Middle"));
        QCOMPARE(tracks->data(tracks->index(2), TrackModel::TitleRole).toString(), QString("Closing"));
        // The disc's track comes after the album's own.
        QCOMPARE(QFileInfo(tracks->pathAt(3)).fileName(), QString("1 Deep.mp3"));

        backend.playTrack(2);
        QCOMPARE(backend.currentTitle(), QString("Closing"));
        QCOMPARE(backend.gainFactor(backend.currentPath()), 1.0);
        backend.setReplayGain(Backend::GainTrack);
        QVERIFY(qAbs(backend.gainFactor(backend.currentPath()) - 0.5) < 0.001);
        // Album gain falls back to the track's when there is none.
        backend.setReplayGain(Backend::GainAlbum);
        QVERIFY(qAbs(backend.gainFactor(backend.currentPath()) - 0.5) < 0.001);
        QCOMPARE(backend.gainFactor(tracks->pathAt(0)), 1.0);
    }

    void backendSearchesTheWholeLibrary() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(root);
        QTRY_VERIFY(!backend.scanning());
        // From a library without it, a search still finds the song.
        backend.selectLibrary(2);
        backend.setFilter("song");
        QCOMPARE(backend.tracks()->rowCount(), 1);
        QCOMPARE(QFileInfo(backend.tracks()->pathAt(0)).fileName(), QString("Song.opus"));
        backend.setFilter("");
        QCOMPARE(backend.tracks()->rowCount(), 4);
    }

    void backendQueuesAndReveals() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        QSignalSpy notices(&backend, &Backend::notice);
        backend.openLibrary(root);
        QTRY_VERIFY(!backend.scanning());

        // Queueing into an empty queue readies its first track, paused.
        backend.selectLibrary(1);
        backend.queueTrack(0, false);
        QVERIFY(!backend.playing());
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("Song.opus"));
        QCOMPARE(notices.last().at(0).toString(), QString("queued"));

        backend.selectLibrary(2);
        backend.queueLibrary(2, true);
        QCOMPARE(backend.queueSize(), 5);
        QCOMPARE(backend.upNext()->rowCount(), 5);
        QCOMPARE(notices.last().at(1).toInt(), 4);
        QCOMPARE(backend.upNext()->data(backend.upNext()->index(1), QueueModel::TitleRole).toString(), QString("1 One"));

        backend.removeFromQueue(1);
        QCOMPARE(backend.upNext()->rowCount(), 4);
        backend.playFromQueue(3);
        QVERIFY(backend.playing());
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("1 Deep.mp3"));
        QCOMPARE(backend.upNext()->rowCount(), 1);

        // Going to it opens the tree down to the disc and selects it.
        backend.collapseLibrary(0);
        QCOMPARE(backend.libraries()->rowCount(), 1);
        QSignalSpy revealed(&backend, &Backend::revealed);
        backend.revealCurrent();
        QCOMPARE(backend.selectedName(), QString("Disc 2"));
        QCOMPARE(revealed.size(), 1);
        QCOMPARE(backend.tracks()->rowOfPath(backend.currentPath()), 0);
    }

    void backendResumesWhereItLeftOff() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        const QString settings = dir.filePath("crate.conf");
        QString playing;
        {
            Backend backend({settings, nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
            backend.openLibrary(root);
            QTRY_VERIFY(!backend.scanning());
            backend.selectLibrary(2);
            backend.playTrack(1);
            backend.seek(42000);
            playing = backend.currentPath();
        }
        Backend again({settings, nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        // Paused, on the same track, at the same place.
        QVERIFY(!again.playing());
        QCOMPARE(again.currentPath(), playing);
        QCOMPARE(again.position(), 42000);
        QCOMPARE(again.queueSize(), 4);
        QCOMPARE(again.queuePosition(), 1);
        QTRY_VERIFY(!again.scanning());
        QCOMPARE(again.selectedName(), QString("Album B"));
        again.play();
        QVERIFY(again.playing());
        QCOMPARE(again.currentPath(), playing);
    }

    void longTracksPickUpWhereTheyWereLeft() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        QVERIFY(write(root + "/Album B/1 One.OGG.len", "61.5\n"));
        QVERIFY(write(root + "/Album B/2 Two.flac.len", "120\n"));
        QVERIFY(write(root + "/Album B/10 Ten.flac.len", "3599.4\n"));
        QVERIFY(write(root + "/Album B/Disc 2/1 Deep.mp3.len", "30\n"));
        const QString settings = dir.filePath("crate.conf");
        const QString ten = root + "/Album B/10 Ten.flac";
        {
            Backend backend({settings, nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
            backend.openLibrary(root);
            QTRY_VERIFY(!backend.scanning());
            backend.selectLibrary(2);
            QTRY_VERIFY(backend.selectedDuration() > 0);
            QCOMPARE(backend.tracks()->pathAt(2), ten);

            // Left partway, the long one starts there again; the short one
            // doesn't.
            backend.playTrack(1);
            backend.seek(60000);
            backend.playTrack(2);
            QCOMPARE(backend.position(), 0);
            backend.seek(600000);
            backend.next();
            backend.playTrack(1);
            QCOMPARE(backend.position(), 0);
            QSignalSpy notices(&backend, &Backend::notice);
            backend.playTrack(2);
            QCOMPARE(backend.position(), 600000);
            QCOMPARE(notices.size(), 1);
            QCOMPARE(notices[0][0].toString(), QString("resumed"));
            backend.seek(1800000);
            backend.playTrack(0);
        }
        // And still after a restart.
        Backend again({settings, nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        QTRY_VERIFY(!again.scanning());
        again.selectLibrary(2);
        again.playTrack(2);
        QCOMPARE(again.currentPath(), ten);
        QCOMPARE(again.position(), 1800000);
    }

    void speedStepsAndIsKept() {
        QTemporaryDir dir;
        const QString settings = dir.filePath("crate.conf");
        {
            Backend backend({settings, nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
            QCOMPARE(backend.speed(), 1.0);
            backend.changeSpeed(1);
            QCOMPARE(backend.speed(), 1.1);
            backend.changeSpeed(-2);
            QCOMPARE(backend.speed(), 0.9);
            backend.cycleSpeed();
            QCOMPARE(backend.speed(), 1.0);
            backend.cycleSpeed();
            QCOMPARE(backend.speed(), 1.25);
            // Set from outside, as MPRIS may, it still steps from there.
            backend.setSpeed(1.3);
            backend.changeSpeed(1);
            QCOMPARE(backend.speed(), 1.5);
            backend.setSpeed(9);
            QCOMPARE(backend.speed(), Backend::fastest);
            backend.changeSpeed(1);
            QCOMPARE(backend.speed(), Backend::fastest);
            backend.setSpeed(1.5);
        }
        Backend again({settings, nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        QCOMPARE(again.speed(), 1.5);
    }

    void aPassagePlaysOverAndOver() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(root);
        QTRY_VERIFY(!backend.scanning());
        backend.selectLibrary(2);
        backend.playTrack(0);

        // B marks where it starts, then where it ends, and goes back to the
        // start; a B right on A marks A again.
        backend.seek(10000);
        backend.markLoop();
        QCOMPARE(backend.loopStart(), 10000);
        QCOMPARE(backend.loopEnd(), -1);
        backend.seek(10500);
        backend.markLoop();
        QCOMPARE(backend.loopStart(), 10500);
        backend.seek(20000);
        backend.markLoop();
        QCOMPARE(backend.loopEnd(), 20000);
        QCOMPARE(backend.position(), 10500);

        // Reaching the end goes back to the start, for no end of times...
        backend.reachedPosition(20000);
        QCOMPARE(backend.position(), 10500);
        QCOMPARE(backend.timesPlayed(), 1);
        backend.reachedPosition(20000);
        QCOMPARE(backend.position(), 10500);

        // ...or as many as asked, then on with the track.
        backend.setRepeatTimes(3);
        backend.reachedPosition(20000);
        QCOMPARE(backend.loopStart(), -1);
        QCOMPARE(backend.position(), 20000);

        // Another track lets a passage go, and B lets it go too.
        backend.seek(1000);
        backend.markLoop();
        backend.seek(5000);
        backend.markLoop();
        backend.markLoop();
        QCOMPARE(backend.loopStart(), -1);
        backend.markLoop();
        QVERIFY(backend.loopStart() >= 0);
        backend.next();
        QCOMPARE(backend.loopStart(), -1);
        QCOMPARE(backend.timesPlayed(), 0);

        backend.cycleRepeatTimes();
        QCOMPARE(backend.repeatTimes(), 5);
    }

    void sleepTimerCyclesAndStopsAtTheEndOfATrack() {
        QTemporaryDir dir;
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(makeLibrary(dir.path()));
        QTRY_VERIFY(!backend.scanning());
        backend.cycleSleep();
        QCOMPARE(backend.sleepMinutes(), 15);
        QVERIFY(backend.sleepEndsAt() > QDateTime::currentDateTime().addSecs(14 * 60));
        for (int i = 0; i < 4; ++i)
            backend.cycleSleep();
        QCOMPARE(backend.sleepMinutes(), -1);

        backend.playTrack(0);
        const QString first = backend.currentPath();
        backend.trackFinished();
        // It moves on to the next track, but doesn't play it.
        QVERIFY(!backend.playing());
        QVERIFY(backend.currentPath() != first);
        QCOMPARE(backend.sleepMinutes(), 0);
        backend.cycleSleep();
        backend.setSleep(0);
        QCOMPARE(backend.sleepMinutes(), 0);
    }

    void textSizeFollowsTheShellsBaseSize() {
        QTemporaryDir dir;
        const QString user = dir.filePath("omarchy/shell.toml");
        const QString themed = dir.filePath("theme/shell.toml");
        TextSize size({user, themed});
        QCOMPARE(size.size(), 12.0);
        QCOMPARE(size.scale(), 1.0);

        QDir().mkpath(dir.filePath("theme"));
        QVERIFY(write(themed, "[bar]\nbase-size = 30\n[font]\nfamily = \"x\"\nbase-size = 15 # bigger\n"));
        QTRY_COMPARE(size.size(), 15.0);
        // The user's own setting wins over the theme's.
        QDir().mkpath(dir.filePath("omarchy"));
        QVERIFY(write(user, "[font]\nbase-size = 18\n"));
        QTRY_COMPARE(size.size(), 18.0);
        QCOMPARE(size.scale(), 1.5);
        QFile::remove(user);
        QTRY_COMPARE(size.size(), 15.0);
    }

    void backendShowsSubLibrariesAsCards() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(root);
        QTRY_VERIFY(!backend.scanning());
        QCOMPARE(backend.cards().size(), 2);
        const QVariantMap album = backend.cards().at(1).toMap();
        QCOMPARE(album.value("name").toString(), QString("Album B"));
        QCOMPARE(album.value("count").toInt(), 4);
        // Opening a card opens the tree to it.
        backend.collapseLibrary(0);
        backend.selectFolder(album.value("path").toString());
        QCOMPARE(backend.selectedName(), QString("Album B"));
        QCOMPARE(backend.cards().size(), 1);
        backend.playFolder(root + "/album a", false);
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("Song.opus"));
        // A search shows no cards.
        backend.setFilter("song");
        QVERIFY(backend.cards().isEmpty());
    }

    void aTracksPictureStandsInForAMissingCover() {
        QTemporaryDir dir;
        const QString music = dir.filePath("Music");
        QVERIFY(QDir().mkpath(music + "/Pictured") && QDir().mkpath(music + "/Plain"));
        QVERIFY(write(music + "/Pictured/1 One.mp3", "x"));
        QVERIFY(write(music + "/Pictured/2 Two.mp3", "x"));
        QImage picture(40, 30, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QVERIFY(picture.save(music + "/Pictured/1 One.mp3.pic", "JPEG"));
        QVERIFY(write(music + "/Plain/1 Bare.mp3", "x"));
        const QString ffmpeg = fakeFfmpeg(dir.path());
        const QString pictured = music + "/Pictured/1 One.mp3";
        const QString bare = music + "/Plain/1 Bare.mp3";

        {
            EmbeddedCovers covers(ffmpeg, dir.filePath("covers"));
            QSignalSpy found(&covers, &EmbeddedCovers::found);
            // Not taken yet: nothing now, and found() once it is.
            QVERIFY(covers.cover(pictured).isEmpty());
            QVERIFY(covers.cover(bare).isEmpty());
            QTRY_COMPARE(found.size(), 1);
            QCOMPARE(found.at(0).at(0).toString(), pictured);
            QTRY_VERIFY(!covers.busy());
            const QString file = covers.cover(pictured);
            QVERIFY(QImage(file).size() == QSize(40, 30));
            QVERIFY(covers.cover(bare).isEmpty());
            QCOMPARE(lines(dir.filePath("pictures")), 2);
        }
        {
            // Each is taken once, the one without a picture included.
            EmbeddedCovers covers(ffmpeg, dir.filePath("covers"));
            QVERIFY(!covers.cover(pictured).isEmpty());
            QVERIFY(covers.cover(bare).isEmpty());
            QVERIFY(!covers.busy());
            QCOMPARE(lines(dir.filePath("pictures")), 2);
            // A track that changes is asked again.
            QVERIFY(write(bare, "changed"));
            QVERIFY(covers.cover(bare).isEmpty());
            QTRY_VERIFY(!covers.busy());
            QCOMPARE(lines(dir.filePath("pictures")), 3);
        }
        {
            // Without ffmpeg there is just no picture.
            EmbeddedCovers covers(dir.filePath("no-ffmpeg"), dir.filePath("other"));
            QVERIFY(covers.cover(pictured).isEmpty());
            QTRY_VERIFY(!covers.busy());
            QVERIFY(covers.cover(pictured).isEmpty());
        }

        // A library without a cover file shows its first track's picture,
        // on its card and in the list, once it has been taken.
        QVERIFY(QDir(dir.filePath("covers")).removeRecursively());
        Backend::Options options{dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"),
                                 fakeProbe(dir.path()), dir.filePath("cache")};
        options.ffmpeg = ffmpeg;
        Backend backend(options);
        backend.openLibrary(music);
        QTRY_VERIFY(!backend.scanning());
        QCOMPARE(backend.cards().size(), 2);
        const auto cardArt = [&](int card) { return backend.cards().at(card).toMap().value("art").toString(); };
        QTRY_VERIFY(!cardArt(0).isEmpty());
        QVERIFY(QImage(QUrl(cardArt(0)).toLocalFile()).size() == QSize(40, 30));
        QTRY_VERIFY(!backend.covers()->busy());
        QVERIFY(cardArt(1).isEmpty());
        const QString art = cardArt(0);
        const int row = backend.libraries()->rowOfPath(music + "/Pictured");
        QTRY_COMPARE(backend.libraries()->data(backend.libraries()->index(row), LibraryModel::ArtRole).toString(), art);
        // The whole library takes it too, from its first track.
        QTRY_COMPARE(backend.selectedArtUrl(), art);
        backend.selectFolder(music + "/Plain");
        QVERIFY(backend.selectedArtUrl().isEmpty());
        backend.selectFolder(music + "/Pictured");
        QCOMPARE(backend.selectedArtUrl(), art);
    }

    void backendKeepsFavoritesAndWhatPlayed() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        const QString settings = dir.filePath("crate.conf");
        {
            Backend backend({settings, nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
            backend.openLibrary(root);
            QTRY_VERIFY(!backend.scanning());
            backend.toggleFavorite(root + "/loose.mp3");
            backend.toggleFavorite(root + "/Album B");
            backend.toggleFavorite(root + "/album a/Song.opus");
            backend.toggleFavorite(root + "/album a/Song.opus");
            QCOMPARE(backend.favorites().size(), 2);

            backend.showFavorites();
            QCOMPARE(backend.view(), int(Backend::ViewFavorites));
            QCOMPARE(backend.tracks()->rowCount(), 1);
            QCOMPARE(backend.cards().size(), 1);
            QCOMPARE(backend.cards().at(0).toMap().value("name").toString(), QString("Album B"));
            // Unstarring in the favorites takes it off the page.
            backend.toggleFavorite(root + "/loose.mp3");
            QCOMPARE(backend.tracks()->rowCount(), 0);
            backend.toggleFavorite(root + "/loose.mp3");

            backend.selectLibrary(2);
            QCOMPARE(backend.view(), int(Backend::ViewLibrary));
            backend.playTrack(0);
            backend.next();
            backend.selectLibrary(1);
            backend.playTrack(0);
        }
        Backend again({settings, nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        QTRY_VERIFY(!again.scanning());
        QCOMPARE(again.favorites().size(), 2);
        again.showRecent();
        // Newest first, with the libraries they're in.
        QCOMPARE(names(again.tracks()->paths()), QStringList({"Song.opus", "2 Two.flac", "1 One.OGG"}));
        QCOMPARE(again.cards().size(), 2);
        QCOMPARE(again.cards().at(0).toMap().value("name").toString(), QString("album a"));
    }

    void backendSortsTheTracks() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        QVERIFY(write(root + "/Album B/1 One.OGG.len", "300"));
        QVERIFY(write(root + "/Album B/2 Two.flac.len", "100"));
        QVERIFY(write(root + "/Album B/10 Ten.flac.len", "200"));
        QVERIFY(write(root + "/Album B/Disc 2/1 Deep.mp3.len", "50"));
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(root);
        QTRY_VERIFY(!backend.scanning());
        backend.selectLibrary(2);
        QCOMPARE(names(backend.tracks()->paths()), QStringList({"1 One.OGG", "2 Two.flac", "10 Ten.flac", "1 Deep.mp3"}));
        backend.setSortOrder(Backend::SortTitle);
        QCOMPARE(names(backend.tracks()->paths()), QStringList({"1 Deep.mp3", "1 One.OGG", "2 Two.flac", "10 Ten.flac"}));
        // By length once the lengths are in.
        backend.setSortOrder(Backend::SortLength);
        QTRY_COMPARE(names(backend.tracks()->paths()), QStringList({"1 Deep.mp3", "2 Two.flac", "10 Ten.flac", "1 One.OGG"}));
        // Playing follows the order shown, and the order is kept.
        backend.playTrack(0);
        backend.next();
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("2 Two.flac"));
        Backend again({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        QCOMPARE(again.sortOrder(), int(Backend::SortLength));
    }

    void backendOpensALibraryAndRemembersIt() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        const QString settings = dir.filePath("crate.conf");
        {
            Backend backend({settings, nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
            QVERIFY(backend.libraryPath().isEmpty());
            backend.openLibrary(root);
            QTRY_VERIFY(!backend.scanning());
            QCOMPARE(backend.selectedLibrary(), 0);
            QCOMPARE(backend.selectedName(), QString("Music"));
            QCOMPARE(backend.selectedTotal(), 6);
            QCOMPARE(backend.tracks()->rowCount(), 6);

            backend.selectLibrary(2);
            QCOMPARE(backend.selectedName(), QString("Album B"));
            QCOMPARE(backend.tracks()->rowCount(), 4);
            backend.expandLibrary(2);
            backend.setVolume(0.4);
            backend.setShuffle(true);
            backend.cycleRepeat();
        }
        Backend again({settings, nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        QCOMPARE(again.libraryPath(), root);
        QCOMPARE(again.volume(), 0.4);
        QVERIFY(again.shuffle());
        QCOMPARE(again.repeat(), int(Backend::RepeatAll));
        QTRY_VERIFY(!again.scanning());
        // It opens where it was left: Album B selected, and open.
        QCOMPARE(again.selectedName(), QString("Album B"));
        QCOMPARE(again.tracks()->rowCount(), 4);
        QCOMPARE(again.libraries()->rowCount(), 4);
    }

    void backendKeepsTheSelectionWhileFolding() {
        QTemporaryDir dir;
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(makeLibrary(dir.path()));
        QTRY_VERIFY(!backend.scanning());
        backend.expandLibrary(2);
        backend.selectLibrary(3);
        QCOMPARE(backend.selectedName(), QString("Disc 2"));
        // Folding the root above it selects the root.
        backend.collapseLibrary(0);
        QCOMPARE(backend.selectedLibrary(), 0);
        QCOMPARE(backend.tracks()->rowCount(), 6);
    }

    void backendPlaysThroughTheLibrary() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(root);
        QTRY_VERIFY(!backend.scanning());
        backend.selectLibrary(2);

        backend.playTrack(2);
        QVERIFY(backend.playing());
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("10 Ten.flac"));
        QCOMPARE(backend.currentTitle(), QString("10 Ten"));
        QCOMPARE(backend.queueSize(), 4);

        backend.trackFinished();
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("1 Deep.mp3"));
        // With repeat off, the end of the library stops on its last track.
        backend.trackFinished();
        QVERIFY(!backend.playing());
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("1 Deep.mp3"));

        backend.setRepeat(Backend::RepeatAll);
        backend.next();
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("1 One.OGG"));
        backend.setRepeat(Backend::RepeatOne);
        backend.trackFinished();
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("1 One.OGG"));
        QVERIFY(backend.playing());

        backend.togglePlay();
        QVERIFY(!backend.playing());
        backend.togglePlay();
        QVERIFY(backend.playing());

        // Picking another library leaves the queue playing what it was.
        backend.selectLibrary(1);
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("1 One.OGG"));
    }

    void backendPlaysOnlyWhatTheSearchShows() {
        QTemporaryDir dir;
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(makeLibrary(dir.path()));
        QTRY_VERIFY(!backend.scanning());
        backend.setFilter("flac");
        QCOMPARE(backend.tracks()->rowCount(), 2);
        backend.playTrack(0);
        QCOMPARE(backend.queueSize(), 2);
        // A new library clears the search.
        backend.selectLibrary(1);
        QCOMPARE(backend.filter(), QString());
    }

    void backendSeesNewMusicArrive() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(root);
        QTRY_VERIFY(!backend.scanning());
        backend.selectLibrary(2);
        QCOMPARE(backend.libraries()->rowCount(), 3);

        // Music lands in a folder that had none, and it becomes a library.
        QVERIFY(write(root + "/Artwork/new.mp3", "x"));
        QTRY_COMPARE_WITH_TIMEOUT(backend.libraries()->rowCount(), 4, 5000);
        QTRY_VERIFY(!backend.scanning());
        QCOMPARE(backend.selectedName(), QString("Album B"));
        QCOMPARE(backend.selectedTotal(), 4);

        // Music that lands in the library playing joins its queue, and
        // stays in it through a restart.
        backend.playTrack(1);
        const QString playing = backend.currentPath();
        QCOMPARE(backend.queueSize(), 4);
        QVERIFY(write(root + "/Album B/9 Nine.flac", "x"));
        QTRY_COMPARE_WITH_TIMEOUT(backend.queueSize(), 5, 5000);
        QCOMPARE(backend.currentPath(), playing);
        QVERIFY(backend.queue().order().contains(root + "/Album B/9 Nine.flac"));
    }

    void mprisControlsThePlayer() {
        // The media keys and the shell reach the player through MPRIS.
        QTemporaryDir dir;
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(makeLibrary(dir.path()));
        QTRY_VERIFY(!backend.scanning());
        Mpris mpris(&backend);
        // Its own name, never another Crate's that may be running beside it.
        const QString service = mpris.serviceName();
        QVERIFY2(QDBusConnection::sessionBus().interface()->isServiceRegistered(service), "not on the session bus");

        QDBusInterface player(service, "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player");
        QVERIFY(player.isValid());
        QCOMPARE(player.property("PlaybackStatus").toString(), QString("Stopped"));
        player.call("PlayPause");
        QVERIFY(backend.playing());
        QCOMPARE(player.property("PlaybackStatus").toString(), QString("Playing"));
        QCOMPARE(qdbus_cast<QVariantMap>(player.property("Metadata")).value("xesam:title").toString(),
                 QString("loose"));
        player.call("Next");
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("Song.opus"));
        player.call("Pause");
        QCOMPARE(player.property("PlaybackStatus").toString(), QString("Paused"));
        player.setProperty("LoopStatus", "Playlist");
        QCOMPARE(backend.repeat(), int(Backend::RepeatAll));
        player.setProperty("Shuffle", true);
        QVERIFY(backend.shuffle());
    }

    void durationsAreMeasuredAndKept() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        QVERIFY(write(root + "/Album B/1 One.OGG.len", "61.5\n"));
        QVERIFY(write(root + "/Album B/2 Two.flac.len", "120\n"));
        QVERIFY(write(root + "/Album B/10 Ten.flac.len", "3599.4\n"));
        QVERIFY(write(root + "/Album B/Disc 2/1 Deep.mp3.len", "N/A\n"));
        const QString probe = fakeProbe(dir.path());
        const QString cache = dir.filePath("cache/tracks.tsv");
        {
            TrackInfo durations(probe, cache);
            QSignalSpy known(&durations, &TrackInfo::known);
            durations.request({root + "/Album B/1 One.OGG", root + "/Album B/2 Two.flac",
                               root + "/Album B/10 Ten.flac", root + "/Album B/Disc 2/1 Deep.mp3"});
            QTRY_VERIFY(!durations.busy());
            QCOMPARE(known.size(), 3);
            QCOMPARE(durations.duration(root + "/Album B/1 One.OGG"), 61500);
            QCOMPARE(durations.duration(root + "/Album B/10 Ten.flac"), 3599400);
            // No answer is no length, and isn't asked again.
            QCOMPARE(durations.duration(root + "/Album B/Disc 2/1 Deep.mp3"), -1);
            durations.request({root + "/Album B/Disc 2/1 Deep.mp3"});
            QVERIFY(!durations.busy());
            // What the player learns counts too.
            durations.learn(root + "/loose.mp3", 5000);
            QCOMPARE(durations.duration(root + "/loose.mp3"), 5000);
        }
        QCOMPARE(lines(dir.filePath("probes")), 4);

        // The next launch reads the cache and measures nothing again...
        TrackInfo again(probe, cache);
        QCOMPARE(again.duration(root + "/Album B/2 Two.flac"), 120000);
        QCOMPARE(again.duration(root + "/loose.mp3"), 5000);
        again.request({root + "/Album B/1 One.OGG", root + "/Album B/2 Two.flac"});
        QVERIFY(!again.busy());
        QCOMPARE(lines(dir.filePath("probes")), 4);
        // A length the player learned still has its tags read.
        QVERIFY(!again.isKnown(root + "/loose.mp3"));
        again.request({root + "/loose.mp3"});
        QVERIFY(again.busy());
        QTRY_VERIFY(!again.busy());
        // ...but a track that changed is measured afresh.
        QVERIFY(write(root + "/Album B/2 Two.flac", "longer now"));
        QVERIFY(write(root + "/Album B/2 Two.flac.len", "200\n"));
        TrackInfo third(probe, cache);
        third.request({root + "/Album B/2 Two.flac"});
        QTRY_COMPARE(third.duration(root + "/Album B/2 Two.flac"), 200000);
    }

    void backendTotalsTheLibrary() {
        QTemporaryDir dir;
        const QString root = makeLibrary(dir.path());
        QVERIFY(write(root + "/Album B/1 One.OGG.len", "60\n"));
        QVERIFY(write(root + "/Album B/2 Two.flac.len", "60\n"));
        QVERIFY(write(root + "/Album B/10 Ten.flac.len", "60\n"));
        QVERIFY(write(root + "/Album B/Disc 2/1 Deep.mp3.len", "90\n"));
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()),
                         dir.filePath("cache")});
        backend.openLibrary(root);
        QTRY_VERIFY(!backend.scanning());
        // The root has tracks with no length, so no total.
        QTRY_VERIFY(!backend.info()->busy());
        QCOMPARE(backend.selectedDuration(), -1);
        backend.selectLibrary(2);
        QTRY_COMPARE(backend.selectedDuration(), 270000);
        QCOMPARE(backend.tracks()->data(backend.tracks()->index(3), TrackModel::DurationRole).toLongLong(), 90000);
    }

    void backendSaysWhenFfprobeIsMissing() {
        QTemporaryDir dir;
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), dir.filePath("no-ffprobe"),
                         dir.filePath("cache")});
        backend.openLibrary(makeLibrary(dir.path()));
        QTRY_COMPARE(backend.problem(), QString("ffprobe-missing"));
    }

    void backendSaysWhatIsWrong() {
        QTemporaryDir dir;
        FakePicker picker;
        Backend backend({dir.filePath("crate.conf"), &picker, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        backend.openLibrary(dir.filePath("gone"));
        QCOMPARE(backend.problem(), QString("missing-library"));
        QCOMPARE(backend.problemDetail(), dir.filePath("gone"));
        backend.clearProblem();
        QVERIFY(backend.problem().isEmpty());

        backend.chooseLibrary();
        QCOMPARE(picker.asked, 1);
        emit picker.failed("boom");
        QCOMPARE(backend.problem(), QString("picker-failed"));
        emit picker.folderSelected(QUrl::fromLocalFile(makeLibrary(dir.path())));
        QVERIFY(backend.problem().isEmpty());
        QTRY_COMPARE(backend.selectedTotal(), 6);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        TextSize textSize({dir.filePath("shell.toml")});
        Backend backend({dir.filePath("crate.conf"), nullptr, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});
        const QString root = makeLibrary(dir.path());
        QVERIFY(write(root + "/loose.mp3.len", "65\n"));
        backend.openLibrary(root);
        QTRY_VERIFY(!backend.scanning());

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("textSize", &textSize);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *count = item(window->contentItem(), "trackCount");
        QVERIFY(count);
        QCOMPARE(count->property("text").toString(), QString("6 tracks"));
        auto *nowPlaying = item(window->contentItem(), "nowPlaying");
        // Lengths show beside the tracks once measured.
        QTRY_COMPARE(item(window->contentItem(), "duration:loose")->property("text").toString(), QString("1:05"));
        QCOMPARE(nowPlaying->property("text").toString(), QString("Nothing playing"));

        // Down and Enter play the second track; Space pauses.
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("Song.opus"));
        QCOMPARE(nowPlaying->property("text").toString(), QString("Song"));
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(!backend.playing());
        QTest::keyClick(window, Qt::Key_N);
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("1 One.OGG"));

        // Tab moves to the libraries; Down picks Album B, Right opens it,
        // Down again goes into Disc 2, and Left goes back up.
        QTest::keyClick(window, Qt::Key_Tab);
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Down);
        QCOMPARE(backend.selectedName(), QString("Album B"));
        QCOMPARE(count->property("text").toString(), QString("4 tracks"));
        QTest::keyClick(window, Qt::Key_Right);
        QTest::keyClick(window, Qt::Key_Right);
        QCOMPARE(backend.selectedName(), QString("Disc 2"));
        QCOMPARE(count->property("text").toString(), QString("1 track"));
        QTest::keyClick(window, Qt::Key_Left);
        QCOMPARE(backend.selectedName(), QString("Album B"));
        QTest::keyClick(window, Qt::Key_Left);
        QCOMPARE(backend.libraries()->rowCount(), 3);
        // Enter on a library plays it from the top.
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(QFileInfo(backend.currentPath()).fileName(), QString("1 One.OGG"));
        QCOMPARE(backend.queueSize(), 4);

        QTest::keyClick(window, Qt::Key_S);
        QVERIFY(backend.shuffle());
        QTest::keyClick(window, Qt::Key_R);
        QCOMPARE(backend.repeat(), int(Backend::RepeatAll));
        const double volume = backend.volume();
        QTest::keyClick(window, Qt::Key_Minus);
        QVERIFY(backend.volume() < volume);
        QTest::keyClick(window, Qt::Key_Plus);
        QCOMPARE(backend.volume(), volume);
        QTest::keyClick(window, Qt::Key_M);
        QVERIFY(backend.muted());

        // Slash searches, and letters go into the field, not the shortcuts.
        QTest::keyClick(window, Qt::Key_Slash);
        auto *search = item(window->contentItem(), "search");
        QTRY_VERIFY(search->hasActiveFocus());
        for (const char key : {'t', 'e', 'n'})
            QTest::keyClick(window, key);
        QCOMPARE(backend.filter(), QString("ten"));
        QVERIFY(backend.shuffle());
        QCOMPARE(count->property("text").toString(), QString("1 match"));
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(backend.filter(), QString());
        QVERIFY(!search->hasActiveFocus());

        // U shows what's up next, A adds the track under the cursor to it,
        // and Delete takes it out again from the panel.
        auto *upNext = item(window->contentItem(), "upNext");
        QVERIFY(!upNext->isVisible());
        QTest::keyClick(window, Qt::Key_U);
        QVERIFY(upNext->isVisible());
        const int queued = backend.queueSize();
        QTest::keyClick(window, Qt::Key_A);
        QCOMPARE(backend.queueSize(), queued + 1);
        QTest::keyClick(window, Qt::Key_Tab);
        QTest::keyClick(window, Qt::Key_End);
        QTest::keyClick(window, Qt::Key_Delete);
        QCOMPARE(backend.queueSize(), queued);
        QTest::keyClick(window, Qt::Key_U);
        QVERIFY(!upNext->isVisible());

        // [ and ] make it slower and faster.
        const double speed = backend.speed();
        QTest::keyClick(window, Qt::Key_BracketRight);
        QVERIFY(backend.speed() > speed);
        QTest::keyClick(window, Qt::Key_BracketLeft);
        QCOMPARE(backend.speed(), speed);

        // L goes from anywhere to the playing track's library.
        backend.selectLibrary(0);
        QTest::keyClick(window, Qt::Key_L);
        QCOMPARE(backend.selectedName(), QFileInfo(backend.currentPath()).dir().dirName());

        // Ctrl+M shrinks the window to the mini player and back.
        auto *mini = item(window->contentItem(), "miniPlayer");
        QTest::keyClick(window, Qt::Key_M, Qt::ControlModifier);
        QVERIFY(mini->isVisible());
        QVERIFY(!item(window->contentItem(), "nowPlayingBar")->isVisible());
        QTest::keyClick(window, Qt::Key_M, Qt::ControlModifier);
        QVERIFY(!mini->isVisible());

        // F11 shows only what's playing, full screen, and Escape goes back.
        auto *cinema = item(window->contentItem(), "cinema");
        QVERIFY(!cinema->isVisible());
        QTest::keyClick(window, Qt::Key_F11);
        QTRY_VERIFY(cinema->isVisible());
        // A leading track number stands apart from the title.
        QCOMPARE(backend.currentTitle(), QString("1 One"));
        QCOMPARE(item(cinema, "cinemaTitle")->property("text").toString(), QString("One"));
        QCOMPARE(item(cinema, "cinemaNumber")->property("text").toString(), QString("1"));
        QTRY_VERIFY(!item(window->contentItem(), "nowPlayingBar")->isVisible());
        // U shows what plays next; Escape closes that first.
        auto *queuePanel = item(cinema, "cinemaQueue");
        QVERIFY(!cinema->property("queueOpen").toBool());
        QTest::keyClick(window, Qt::Key_U);
        QVERIFY(cinema->property("queueOpen").toBool());
        QTRY_VERIFY(queuePanel->isVisible());
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!cinema->property("queueOpen").toBool());
        QVERIFY(cinema->isVisible());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!cinema->isVisible());
        QVERIFY(item(window->contentItem(), "nowPlayingBar")->isVisible());

        // F stars the track under the cursor; Shift+F shows the favorites,
        // and H what played lately.
        QTest::keyClick(window, Qt::Key_F);
        QCOMPARE(backend.favorites().size(), 1);
        QTest::keyClick(window, Qt::Key_F, Qt::ShiftModifier);
        QCOMPARE(backend.view(), int(Backend::ViewFavorites));
        QCOMPARE(item(window->contentItem(), "libraryName")->property("text").toString(), QString("Favorites"));
        QCOMPARE(backend.tracks()->rowCount(), 1);
        QTest::keyClick(window, Qt::Key_H);
        QCOMPARE(backend.view(), int(Backend::ViewRecent));
        QVERIFY(backend.tracks()->rowCount() > 0);
        QTest::keyClick(window, Qt::Key_L);
        QCOMPARE(backend.view(), int(Backend::ViewLibrary));

        // The Menu key opens the actions for the selected track.
        auto *actions = window->findChild<QObject *>("actions");
        QTest::keyClick(window, Qt::Key_Menu);
        QTRY_VERIFY(actions->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!actions->property("visible").toBool());

        // A problem shows in the window, and Escape dismisses it.
        backend.openLibrary(dir.filePath("gone"));
        auto *problem = item(window->contentItem(), "problemText");
        QVERIFY(problem->isVisible());
        QCOMPARE(problem->property("text").toString(),
                 QString("The folder %1 doesn't exist any more.").arg(dir.filePath("gone")));
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!problem->isVisible());

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

    void windowShowsTheWayInWithNoLibrary() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        TextSize textSize({dir.filePath("shell.toml")});
        FakePicker picker;
        Backend backend({dir.filePath("crate.conf"), &picker, false, dir.filePath("art"), fakeProbe(dir.path()), dir.filePath("cache")});

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("textSize", &textSize);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        QVERIFY(item(window->contentItem(), "empty")->isVisible());
        // Space and Enter with nothing to play do nothing, quietly.
        QTest::keyClick(window, Qt::Key_Space);
        QTest::keyClick(window, Qt::Key_Return);
        QVERIFY(!backend.playing());
        QTest::keyClick(window, Qt::Key_O);
        QCOMPARE(picker.asked, 1);

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(CrateTests)
#include "crate_tests.moc"
