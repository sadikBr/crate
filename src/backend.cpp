#include "backend.h"

#include <QAudioOutput>
#include <QCoreApplication>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QUrl>
#include <QtAudio>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

#include "durations.h"
#include "folderpicker.h"

namespace {
QString settingsFile(const QString &given) {
    if (!given.isEmpty())
        return given;
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/crate/crate.conf";
}

// Pressing Previous this far into a track starts it over instead.
constexpr qint64 restartAfter = 3000;
} // namespace

Backend::Backend(const Options &options, QObject *parent)
    : QObject(parent), m_settings(settingsFile(options.settingsPath), QSettings::IniFormat),
      m_picker(options.picker), m_audio(options.audio),
      m_artDirectory(!options.artDirectory.isEmpty()
                         ? options.artDirectory
                         : QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/crate") {
    m_volume = std::clamp(m_settings.value("volume", 0.8).toDouble(), 0.0, 1.0);
    m_shuffle = m_settings.value("shuffle", false).toBool();
    m_repeat = std::clamp(m_settings.value("repeat", int(RepeatOff)).toInt(), int(RepeatOff), int(RepeatOne));

    connect(&m_scan, &QFutureWatcher<ScanResult>::finished, this, &Backend::scanFinished);

    const QString cache = !options.cacheDirectory.isEmpty()
                              ? options.cacheDirectory
                              : QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/crate";
    m_durations = new Durations(options.ffprobe, cache + "/durations.tsv", this);
    m_tracks.setDurations(m_durations);
    m_totalSoon.setSingleShot(true);
    m_totalSoon.setInterval(150);
    connect(&m_totalSoon, &QTimer::timeout, this, &Backend::updateTotal);
    connect(m_durations, &Durations::known, this, [this] {
        if (m_selectedDuration < 0 && !m_totalSoon.isActive())
            m_totalSoon.start();
    });
    connect(m_durations, &Durations::missingTool, this, [this] { setProblem("ffprobe-missing"); });

    // A burst of changes (a whole album copied in) rescans once it settles.
    m_rescanSoon.setSingleShot(true);
    m_rescanSoon.setInterval(750);
    connect(&m_rescanSoon, &QTimer::timeout, this, &Backend::rescan);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_rescanSoon.start(); });

    if (m_picker) {
        connect(m_picker, &FolderPicker::folderSelected, this,
                [this](const QUrl &url) { openLibrary(url.toLocalFile()); });
        connect(m_picker, &FolderPicker::failed, this,
                [this](const QString &message) { setProblem("picker-failed", message); });
    }

    const QString saved = m_settings.value("library").toString();
    if (!saved.isEmpty())
        openLibrary(saved);
}

Backend::~Backend() {
    m_scan.waitForFinished();
    if (!m_embeddedArt.isEmpty())
        QFile::remove(m_embeddedArt);
}

QString Backend::artUrl() const {
    return m_art.isEmpty() ? QString() : QUrl::fromLocalFile(m_art).toString();
}

QString Backend::selectedArtUrl() const {
    return m_selectedArt.isEmpty() ? QString() : QUrl::fromLocalFile(m_selectedArt).toString();
}

void Backend::setArt(const QString &path) {
    if (path == m_art)
        return;
    m_art = path;
    emit artChanged();
}

void Backend::showEmbeddedArt(const QImage &image) {
    // A picture inside the file has no path of its own: write it where it
    // has one, under a new name each time so nothing shows a cached old one.
    if (image.isNull() || !QDir().mkpath(m_artDirectory))
        return;
    const QString path = QStringLiteral("%1/cover-%2-%3.png")
                             .arg(m_artDirectory)
                             .arg(QCoreApplication::applicationPid())
                             .arg(++m_embeddedCount);
    const QImage scaled = image.width() > 1024 || image.height() > 1024
                              ? image.scaled(1024, 1024, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                              : image;
    if (!scaled.save(path, "PNG"))
        return;
    const QString old = m_embeddedArt;
    m_embeddedArt = path;
    setArt(path);
    if (!old.isEmpty())
        QFile::remove(old);
}

QString Backend::selectedName() const {
    const int node = m_libraries.nodeAt(m_selected);
    return node >= 0 ? m_libraries.tree()[node].name : QString();
}

int Backend::selectedTotal() const {
    const int node = m_libraries.nodeAt(m_selected);
    return node >= 0 ? m_libraries.tree()[node].total : 0;
}

QStringList Backend::selectedTrail() const {
    QStringList trail;
    const LibraryTree &tree = m_libraries.tree();
    for (int node = m_libraries.nodeAt(m_selected); node >= 0 && tree[node].parent >= 0; node = tree[node].parent)
        trail.prepend(tree[tree[node].parent].name);
    return trail;
}

int Backend::selectedChildren() const {
    const int node = m_libraries.nodeAt(m_selected);
    return node >= 0 ? int(m_libraries.tree()[node].children.size()) : 0;
}

QString Backend::currentTitle() const {
    if (!m_title.isEmpty())
        return m_title;
    return m_queue.isEmpty() ? QString() : TrackModel::titleOf(m_queue.current());
}

// The library

void Backend::openLibrary(const QString &path) {
    if (path.isEmpty())
        return;
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (!QFileInfo(clean).isDir()) {
        setProblem("missing-library", clean);
        return;
    }
    const bool other = clean != m_libraryPath;
    m_libraryPath = clean;
    m_settings.setValue("library", clean);
    if (other) {
        // A different library starts with only its root open and selected.
        m_libraries.setTree({});
        m_tracks.setTracks({}, {});
        m_selected = -1;
        emit selectedLibraryChanged();
        emit libraryChanged();
    }
    // A library that opens answers any earlier trouble finding one.
    if (m_problem != "play-failed")
        clearProblem();
    rescan();
}

void Backend::chooseLibrary() {
    if (!m_picker) {
        setProblem("picker-failed", tr("The XDG desktop portal file chooser is not available."));
        return;
    }
    m_picker->chooseFolder(m_libraryPath);
}

void Backend::rescan() {
    if (m_libraryPath.isEmpty())
        return;
    // A newer scan replaces one still running; the watcher only reports the
    // future it holds.
    const QString root = m_libraryPath;
    m_scan.setFuture(QtConcurrent::run([root] {
        ScanResult result{root, {}, {}};
        result.tree = Library::scan(root, &result.folders);
        return result;
    }));
    if (!m_scanning) {
        m_scanning = true;
        emit scanningChanged();
    }
}

void Backend::scanFinished() {
    const ScanResult result = m_scan.result();
    if (result.root != m_libraryPath)
        return;

    if (result.tree.isEmpty()) {
        setProblem(QFileInfo(result.root).exists() ? "unreadable-library" : "missing-library", result.root);
        m_libraries.setTree({});
    } else {
        const int oldNode = m_libraries.nodeAt(m_selected);
        const QString selectedPath = oldNode >= 0 ? m_libraries.tree()[oldNode].path : QString();
        m_libraries.setTree(result.tree, m_libraries.expandedPaths());
        // The selection follows its folder through a rescan, or falls back
        // to the root when the folder went away.
        const int row = selectedPath.isEmpty() ? 0 : m_libraries.rowOfPath(selectedPath);
        m_selected = std::max(row, 0);
    }
    if (m_libraries.rowCount() == 0)
        m_selected = -1;
    emit selectedLibraryChanged();
    showSelectedTracks();

    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    if (!result.folders.isEmpty())
        m_watcher.addPaths(result.folders);

    m_scanning = false;
    emit scanningChanged();
}

void Backend::showSelectedTracks() {
    const int node = m_libraries.nodeAt(m_selected);
    const QString art = Library::libraryArt(m_libraries.tree(), node);
    if (art != m_selectedArt) {
        m_selectedArt = art;
        emit selectedArtChanged();
    }
    if (node < 0) {
        m_tracks.setTracks({}, {});
    } else {
        const QStringList paths = Library::tracks(m_libraries.tree(), node);
        m_tracks.setTracks(m_libraries.tree()[node].path, paths);
        m_durations->request(paths);
    }
    updateTotal();
}

void Backend::updateTotal() {
    const qint64 total = m_tracks.totalDuration();
    if (total == m_selectedDuration)
        return;
    m_selectedDuration = total;
    emit selectedDurationChanged();
}

void Backend::selectLibrary(int row) {
    if (m_libraries.rowCount() == 0)
        return;
    row = std::clamp(row, 0, m_libraries.rowCount() - 1);
    if (row == m_selected)
        return;
    m_selected = row;
    if (!m_filter.isEmpty()) {
        m_filter.clear();
        m_tracks.setFilter({});
        emit filterChanged();
    }
    emit selectedLibraryChanged();
    showSelectedTracks();
}

// Rows above the selection come and go as folders open and close, so the
// selection is kept by folder; collapsing a folder around it selects the
// folder itself.
void Backend::reselect(int node) {
    const int row = m_libraries.visibleRowOf(node);
    if (row == m_selected)
        return;
    const bool moved = m_libraries.nodeAt(row) != node;
    m_selected = row;
    emit selectedLibraryChanged();
    if (moved)
        showSelectedTracks();
}

void Backend::expandLibrary(int row) {
    const int node = m_libraries.nodeAt(m_selected);
    if (m_libraries.expand(row))
        reselect(node);
}

void Backend::collapseLibrary(int row) {
    const int node = m_libraries.nodeAt(m_selected);
    if (m_libraries.collapse(row))
        reselect(node);
}

void Backend::toggleLibrary(int row) {
    if (m_libraries.data(m_libraries.index(row), LibraryModel::ExpandedRole).toBool())
        collapseLibrary(row);
    else
        expandLibrary(row);
}

void Backend::setFilter(const QString &filter) {
    if (filter == m_filter)
        return;
    m_filter = filter;
    m_tracks.setFilter(filter);
    emit filterChanged();
}

// Playing

void Backend::playTrack(int row) {
    const QStringList paths = m_tracks.visiblePaths();
    if (row < 0 || row >= paths.size())
        return;
    m_queue.set(paths, row, m_shuffle);
    startCurrent();
}

void Backend::playAll() {
    const int count = m_tracks.rowCount();
    if (count > 0)
        playTrack(m_shuffle ? int(QRandomGenerator::global()->bounded(count)) : 0);
}

void Backend::shuffleAll() {
    setShuffle(true);
    playAll();
}

void Backend::ensurePlayer() {
    // Made on the first play, not at launch: Qt Multimedia's FFmpeg backend
    // probes the GPU's decoders when the first player is created, which
    // would slow every launch.
    if (m_player || !m_audio)
        return;
    m_output = new QAudioOutput(this);
    m_player = new QMediaPlayer(this);
    m_player->setAudioOutput(m_output);
    applyVolume();

    connect(m_player, &QMediaPlayer::positionChanged, this, [this](qint64 position) {
        m_position = position;
        emit positionChanged();
    });
    connect(m_player, &QMediaPlayer::durationChanged, this, [this](qint64 duration) {
        m_duration = duration;
        m_durations->learn(m_queue.current(), duration);
        emit durationChanged();
    });
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia)
            trackFinished();
    });
    connect(m_player, &QMediaPlayer::metaDataChanged, this, [this] {
        const QMediaMetaData data = m_player->metaData();
        m_title = data.stringValue(QMediaMetaData::Title).trimmed();
        m_artist = data.stringValue(QMediaMetaData::ContributingArtist).trimmed();
        if (m_artist.isEmpty())
            m_artist = data.stringValue(QMediaMetaData::AlbumArtist).trimmed();
        m_album = data.stringValue(QMediaMetaData::AlbumTitle).trimmed();
        // A picture beside the music wins; the one inside the file is for
        // music kept without one.
        if (m_art.isEmpty() || m_art == m_embeddedArt) {
            showEmbeddedArt(data.value(QMediaMetaData::CoverArtImage).value<QImage>());
        }
        emit currentChanged();
    });
    connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error error, const QString &message) {
        if (error == QMediaPlayer::NoError)
            return;
        setProblem("play-failed", QFileInfo(m_queue.current()).fileName() + (message.isEmpty() ? "" : " — " + message));
        setPlaying(false);
    });
}

void Backend::startCurrent() {
    m_title.clear();
    m_artist.clear();
    m_album.clear();
    m_position = 0;
    m_duration = 0;
    if (m_problem == "play-failed")
        clearProblem();
    emit currentChanged();
    emit positionChanged();
    emit durationChanged();
    setArt(m_queue.isEmpty() ? QString() : Library::trackArt(m_queue.current(), m_libraryPath));
    if (m_queue.isEmpty()) {
        stop();
        return;
    }
    ensurePlayer();
    if (m_player) {
        m_player->setSource(QUrl::fromLocalFile(m_queue.current()));
        m_player->play();
    }
    setPlaying(true);
}

void Backend::setPlaying(bool playing) {
    if (playing == m_playing)
        return;
    m_playing = playing;
    emit playingChanged();
}

void Backend::togglePlay() {
    if (m_playing)
        pause();
    else
        play();
}

void Backend::play() {
    if (m_queue.isEmpty()) {
        playTrack(0);
        return;
    }
    if (m_problem == "play-failed") {
        // The track that failed: try it again from the start.
        startCurrent();
        return;
    }
    if (m_player)
        m_player->play();
    setPlaying(true);
}

void Backend::pause() {
    if (m_player)
        m_player->pause();
    setPlaying(false);
}

void Backend::stop() {
    if (m_player)
        m_player->stop();
    setPlaying(false);
    m_position = 0;
    emit positionChanged();
}

void Backend::next() {
    if (m_queue.next(m_repeat != RepeatOff))
        startCurrent();
}

void Backend::previous() {
    if (m_position > restartAfter || !m_queue.previous(m_repeat != RepeatOff))
        seek(0);
    else
        startCurrent();
}

void Backend::trackFinished() {
    if (m_repeat == RepeatOne) {
        seek(0);
        play();
    } else if (m_queue.next(m_repeat == RepeatAll)) {
        startCurrent();
    } else {
        // The end of the library: stop on the last track, ready to play it again.
        setPlaying(false);
        m_position = 0;
        emit positionChanged();
    }
}

void Backend::seek(qint64 milliseconds) {
    if (m_queue.isEmpty())
        return;
    milliseconds = std::max<qint64>(0, m_duration > 0 ? std::min(milliseconds, m_duration) : milliseconds);
    if (m_player)
        m_player->setPosition(milliseconds);
    m_position = milliseconds;
    emit positionChanged();
    emit seeked(milliseconds);
}

void Backend::seekBy(qint64 milliseconds) {
    seek(m_position + milliseconds);
}

// Settings that stick

void Backend::setVolume(double volume) {
    volume = std::clamp(volume, 0.0, 1.0);
    if (qFuzzyCompare(volume + 1, m_volume + 1) && !m_muted)
        return;
    m_volume = volume;
    m_muted = false;
    m_settings.setValue("volume", volume);
    applyVolume();
    emit volumeChanged();
}

void Backend::changeVolume(double by) {
    setVolume(m_volume + by);
}

void Backend::setMuted(bool muted) {
    if (muted == m_muted)
        return;
    m_muted = muted;
    applyVolume();
    emit volumeChanged();
}

void Backend::applyVolume() {
    if (!m_output)
        return;
    // The slider moves in steps the ear hears as even, not in raw amplitude.
    m_output->setVolume(float(QtAudio::convertVolume(m_volume, QtAudio::LogarithmicVolumeScale,
                                                     QtAudio::LinearVolumeScale)));
    m_output->setMuted(m_muted);
}

void Backend::setShuffle(bool shuffle) {
    if (shuffle == m_shuffle)
        return;
    m_shuffle = shuffle;
    m_queue.setShuffle(shuffle);
    m_settings.setValue("shuffle", shuffle);
    emit shuffleChanged();
    emit currentChanged();
}

void Backend::setRepeat(int repeat) {
    repeat = std::clamp(repeat, int(RepeatOff), int(RepeatOne));
    if (repeat == m_repeat)
        return;
    m_repeat = repeat;
    m_settings.setValue("repeat", repeat);
    emit repeatChanged();
}

void Backend::cycleRepeat() {
    setRepeat((m_repeat + 1) % 3);
}

void Backend::setProblem(const QString &problem, const QString &detail) {
    m_problem = problem;
    m_problemDetail = detail;
    emit problemChanged();
}

void Backend::clearProblem() {
    if (m_problem.isEmpty())
        return;
    setProblem({}, {});
}
