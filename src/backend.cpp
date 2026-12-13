#include "backend.h"

#include <QAudioOutput>
#include <QClipboard>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QtAudio>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <limits>

#include "folderpicker.h"
#include "embeddedcovers.h"
#include "trackinfo.h"

namespace {
// A track this long is one to come back to partway.
constexpr qint64 longTrack = 10 * 60 * 1000;
// Closer than this to either end, it starts from the top next time.
constexpr qint64 placeMargin = 30 * 1000;
constexpr int placesKept = 300;
const QList<double> speedSteps{0.5, 0.75, 0.9, 1.0, 1.1, 1.25, 1.5, 1.75, 2.0};
const QList<double> speedCycle{1.0, 1.25, 1.5, 2.0, 0.75};
const QList<int> timesCycle{0, 2, 3, 5, 7, 10};
// A passage shorter than this is a slip of the key, not a passage.
constexpr qint64 shortestLoop = 1000;
QString settingsFile(const QString &given) {
    if (!given.isEmpty())
        return given;
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/crate/crate.conf";
}

// Pressing Previous this far into a track starts it over instead.
constexpr qint64 restartAfter = 3000;
// The next track is loaded this long before the playing one ends.
constexpr qint64 preloadBefore = 15000;
// How long the sleep timer takes to fade the music out.
constexpr int fadeLength = 8000;
const QList<int> sleepSteps{0, 15, 30, 45, 60, -1};

QStringList toStrings(const QJsonValue &value) {
    QStringList strings;
    for (const QJsonValue &item : value.toArray())
        strings << item.toString();
    return strings;
}
} // namespace

Backend::Backend(const Options &options, QObject *parent)
    : QObject(parent), m_settings(settingsFile(options.settingsPath), QSettings::IniFormat),
      m_picker(options.picker), m_audio(options.audio),
      m_artDirectory(!options.artDirectory.isEmpty()
                         ? options.artDirectory
                         : QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/crate") {
    m_sessionFile = QFileInfo(m_settings.fileName()).absolutePath() + "/session.json";
    m_volume = std::clamp(m_settings.value("volume", 0.8).toDouble(), 0.0, 1.0);
    m_shuffle = m_settings.value("shuffle", false).toBool();
    m_repeat = std::clamp(m_settings.value("repeat", int(RepeatOff)).toInt(), int(RepeatOff), int(RepeatOne));
    m_gain = std::clamp(m_settings.value("replayGain", int(GainOff)).toInt(), int(GainOff), int(GainAlbum));
    m_sort = std::clamp(m_settings.value("sort", int(SortAlbum)).toInt(), int(SortAlbum), int(SortAdded));
    m_speed = std::clamp(m_settings.value("speed", 1.0).toDouble(), slowest, fastest);
    m_repeatTimes = std::max(0, m_settings.value("repeatTimes", 0).toInt());
    m_favorites = m_settings.value("favorites").toStringList();
    m_recent = m_settings.value("recent").toStringList();

    const QString cache = !options.cacheDirectory.isEmpty()
                              ? options.cacheDirectory
                              : QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/crate";
    m_info = new TrackInfo(options.ffprobe, cache + "/tracks.tsv", this);
    m_tracks.setInfo(m_info);
    m_upNext = new QueueModel(&m_queue, m_info, this);
    connect(m_info, &TrackInfo::known, this, [this](const QString &path) {
        if (m_selectedDuration < 0 && !m_totalSoon.isActive())
            m_totalSoon.start();
        // The playing track's title and gain, now that its tags are in.
        if (path == m_queue.current()) {
            emit currentChanged();
            applyVolume();
        }
    });
    connect(m_info, &TrackInfo::missingTool, this, [this] { setProblem("ffprobe-missing"); });

    const QString ffmpeg = !options.ffmpeg.isEmpty()   ? options.ffmpeg
                           : !options.ffprobe.isEmpty() ? QFileInfo(options.ffprobe).absolutePath() + "/ffmpeg"
                                                        : QString();
    m_covers = new EmbeddedCovers(ffmpeg, cache + "/covers", this);
    m_libraries.setEmbeddedArt([this](const QString &track) { return m_covers->cover(track); });
    // Pictures come in a few at a time; the cards change once they settle.
    m_coversSoon.setSingleShot(true);
    m_coversSoon.setInterval(150);
    connect(&m_coversSoon, &QTimer::timeout, this, &Backend::refreshCovers);
    connect(m_covers, &EmbeddedCovers::found, this, [this] { m_coversSoon.start(); });

    connect(&m_scan, &QFutureWatcher<ScanResult>::finished, this, &Backend::scanFinished);

    // A burst of changes (a whole album copied in) rescans once it settles.
    m_rescanSoon.setSingleShot(true);
    m_rescanSoon.setInterval(750);
    connect(&m_rescanSoon, &QTimer::timeout, this, &Backend::rescan);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_rescanSoon.start(); });

    m_totalSoon.setSingleShot(true);
    m_totalSoon.setInterval(150);
    connect(&m_totalSoon, &QTimer::timeout, this, &Backend::updateTotal);

    m_saveSoon.setSingleShot(true);
    m_saveSoon.setInterval(1500);
    connect(&m_saveSoon, &QTimer::timeout, this, &Backend::saveSession);

    m_sleep.setSingleShot(true);
    connect(&m_sleep, &QTimer::timeout, this, &Backend::sleepNow);
    m_fade.setDuration(fadeLength);
    m_fade.setStartValue(1.0);
    m_fade.setEndValue(0.0);
    connect(&m_fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        m_fadeLevel = value.toDouble();
        applyVolume();
    });
    connect(&m_fade, &QVariantAnimation::finished, this, [this] {
        pause();
        m_fadeLevel = 1.0;
        applyVolume();
        setSleep(0);
        emit notice("slept", 0);
    });

    if (m_picker) {
        connect(m_picker, &FolderPicker::folderSelected, this,
                [this](const QUrl &url) { openLibrary(url.toLocalFile()); });
        connect(m_picker, &FolderPicker::failed, this,
                [this](const QString &message) { setProblem("picker-failed", message); });
    }

    loadSession();
    const QString saved = m_settings.value("library").toString();
    if (!saved.isEmpty())
        openLibrary(saved);
}

Backend::~Backend() {
    saveSession();
    m_scan.waitForFinished();
    if (!m_embeddedArt.isEmpty())
        QFile::remove(m_embeddedArt);
}

QString Backend::libraryName() const {
    return QFileInfo(m_libraryPath).fileName();
}

QString Backend::selectedName() const {
    const int node = m_libraries.nodeAt(m_selected);
    return node >= 0 ? m_libraries.tree()[node].name : QString();
}

QString Backend::selectedPath() const {
    const int node = m_libraries.nodeAt(m_selected);
    return node >= 0 ? m_libraries.tree()[node].path : QString();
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
    if (m_queue.isEmpty())
        return {};
    if (!m_title.isEmpty())
        return m_title;
    const QString tagged = m_info->tags(m_queue.current()).title;
    return tagged.isEmpty() ? TrackModel::titleOf(m_queue.current()) : tagged;
}

QString Backend::currentArtist() const {
    return !m_artist.isEmpty() || m_queue.isEmpty() ? m_artist : m_info->tags(m_queue.current()).artist;
}

QString Backend::currentAlbum() const {
    return !m_album.isEmpty() || m_queue.isEmpty() ? m_album : m_info->tags(m_queue.current()).album;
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
    if (other && !m_libraryPath.isEmpty())
        m_sessionPending = false;
    m_libraryPath = clean;
    m_settings.setValue("library", clean);
    if (other) {
        // A different library starts with only its root open and selected;
        // only the first, at launch, resumes the session.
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
        // The selection follows its folder through a rescan, or falls back
        // to the root when the folder went away; a resumed session puts
        // back what was open and selected.
        const int oldNode = m_libraries.nodeAt(m_selected);
        QString selectedPath = oldNode >= 0 ? m_libraries.tree()[oldNode].path : QString();
        QSet<QString> expanded = m_libraries.expandedPaths();
        if (m_sessionPending) {
            selectedPath = m_sessionSelected;
            expanded = QSet<QString>(m_sessionExpanded.begin(), m_sessionExpanded.end());
            m_sessionPending = false;
        }
        m_libraries.setTree(result.tree, expanded);
        const int row = selectedPath.isEmpty() ? 0 : m_libraries.rowOfPath(selectedPath);
        m_selected = std::max(row, 0);
    }
    if (m_libraries.rowCount() == 0)
        m_selected = -1;
    emit selectedLibraryChanged();
    showSelectedTracks();
    queueArrivals();

    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    if (!result.folders.isEmpty())
        m_watcher.addPaths(result.folders);

    m_scanning = false;
    emit scanningChanged();
}

QString Backend::artOf(int node) {
    return Library::libraryArt(m_libraries.tree(), node, [this](const QString &track) { return m_covers->cover(track); });
}

void Backend::refreshCovers() {
    m_libraries.refreshArt();
    const int node = m_libraries.nodeAt(m_selected);
    const QString art = m_view == ViewLibrary ? artOf(node) : QString();
    if (art != m_selectedArt) {
        m_selectedArt = art;
        emit selectedArtChanged();
    }
    bool changed = false;
    for (QVariant &card : m_cards) {
        QVariantMap map = card.toMap();
        if (!map.value("art").toString().isEmpty())
            continue;
        const QString cover = artOf(nodeOfPath(map.value("path").toString()));
        if (cover.isEmpty())
            continue;
        map["art"] = QUrl::fromLocalFile(cover).toString();
        card = map;
        changed = true;
    }
    if (changed)
        emit cardsChanged();
}

void Backend::showSelectedTracks() {
    const LibraryTree &tree = m_libraries.tree();
    const int node = m_libraries.nodeAt(m_selected);
    const QString art = m_view == ViewLibrary ? artOf(node) : QString();
    if (art != m_selectedArt) {
        m_selectedArt = art;
        emit selectedArtChanged();
    }

    QVariantList cards;
    if (tree.isEmpty() || node < 0) {
        m_tracks.setTracks({}, {});
    } else if (!m_filter.isEmpty()) {
        // A search looks through the whole library.
        const QStringList paths = sorted(Library::tracks(tree, 0));
        m_tracks.setTracks(tree[0].path, paths);
        m_tracks.setFilter(m_filter);
        m_info->request(paths);
    } else {
        QStringList paths;
        QList<int> cardNodes;
        QString base = tree[0].path;
        if (m_view == ViewFavorites) {
            for (const QString &favorite : std::as_const(m_favorites)) {
                const int library = nodeOfPath(favorite);
                if (library >= 0)
                    cardNodes << library;
                else if (QFileInfo(favorite).isFile())
                    paths << favorite;
            }
            paths = sorted(paths);
        } else if (m_view == ViewRecent) {
            // In the order they played, and the libraries they're in.
            for (const QString &path : std::as_const(m_recent)) {
                if (!QFileInfo(path).isFile() || !path.startsWith(base + '/'))
                    continue;
                paths << path;
                const int library = m_libraries.nodeOfFolder(QFileInfo(path).absolutePath());
                if (library > 0 && !cardNodes.contains(library) && cardNodes.size() < 8)
                    cardNodes << library;
            }
        } else {
            paths = sorted(Library::tracks(tree, node));
            cardNodes = tree[node].children;
            base = tree[node].path;
        }
        m_tracks.setFilter({});
        m_tracks.setTracks(base, paths);
        m_info->request(paths);
        for (const int library : std::as_const(cardNodes)) {
            const QString cover = artOf(library);
            cards << QVariantMap{{"name", tree[library].name},
                                 {"path", tree[library].path},
                                 {"art", cover.isEmpty() ? QString() : QUrl::fromLocalFile(cover).toString()},
                                 {"count", tree[library].total}};
        }
    }
    if (cards != m_cards) {
        m_cards = cards;
        emit cardsChanged();
    }
    updateTotal();
}

QStringList Backend::sorted(const QStringList &paths) const {
    if (m_sort == SortAlbum)
        return TrackModel::inAlbumOrder(paths, m_info);
    QStringList order = paths;
    if (m_sort == SortTitle) {
        QHash<QString, QString> titles;
        for (const QString &path : paths) {
            const QString tagged = m_info->tags(path).title;
            titles.insert(path, tagged.isEmpty() ? TrackModel::titleOf(path) : tagged);
        }
        std::stable_sort(order.begin(), order.end(), [&](const QString &a, const QString &b) {
            return Library::naturalCompare(titles[a], titles[b]) < 0;
        });
    } else if (m_sort == SortLength) {
        // Shortest first; those not measured yet go last.
        const auto length = [this](const QString &path) {
            const qint64 ms = m_info->duration(path);
            return ms < 0 ? std::numeric_limits<qint64>::max() : ms;
        };
        std::stable_sort(order.begin(), order.end(),
                         [&](const QString &a, const QString &b) { return length(a) < length(b); });
    } else {
        // Newest first.
        QHash<QString, qint64> added;
        for (const QString &path : paths) {
            const QFileInfo info(path);
            const QDateTime born = info.birthTime();
            added.insert(path, (born.isValid() ? born : info.lastModified()).toMSecsSinceEpoch());
        }
        std::stable_sort(order.begin(), order.end(),
                         [&](const QString &a, const QString &b) { return added[a] > added[b]; });
    }
    return order;
}

void Backend::updateTotal() {
    const qint64 total = m_filter.isEmpty() ? m_tracks.totalDuration() : -1;
    if (total == m_selectedDuration)
        return;
    const bool nowKnown = m_selectedDuration < 0 && total >= 0;
    m_selectedDuration = total;
    emit selectedDurationChanged();
    // Sorting by length waits on the lengths: once they're all in, the list
    // sorts again by them.
    if (nowKnown && m_sort == SortLength && m_view != ViewRecent && m_filter.isEmpty())
        showSelectedTracks();
}

void Backend::setView(int view) {
    if (!m_filter.isEmpty()) {
        m_filter.clear();
        emit filterChanged();
    }
    if (view != m_view) {
        m_view = view;
        emit viewChanged();
        emit selectedLibraryChanged();
    }
    showSelectedTracks();
}

void Backend::showFavorites() {
    setView(ViewFavorites);
}

void Backend::showRecent() {
    setView(ViewRecent);
}

int Backend::nodeOfPath(const QString &path) const {
    const int node = m_libraries.nodeOfFolder(path);
    return node >= 0 && m_libraries.tree()[node].path == path ? node : -1;
}

void Backend::selectFolder(const QString &path) {
    const int node = nodeOfPath(path);
    if (node < 0)
        return;
    const int row = m_libraries.reveal(node);
    if (row == m_selected && m_view == ViewLibrary && m_filter.isEmpty()) {
        emit selectedLibraryChanged();
        return;
    }
    selectLibrary(row);
}

void Backend::playFolder(const QString &path, bool shuffled) {
    playNode(nodeOfPath(path), shuffled);
}

void Backend::toggleFavorite(const QString &path) {
    if (path.isEmpty())
        return;
    const bool added = m_favorites.removeAll(path) == 0;
    if (added)
        m_favorites.prepend(path);
    m_settings.setValue("favorites", m_favorites);
    emit favoritesChanged();
    emit notice(added ? "favorited" : "unfavorited", 0);
    if (m_view == ViewFavorites && m_filter.isEmpty())
        showSelectedTracks();
}

void Backend::setSortOrder(int order) {
    order = std::clamp(order, int(SortAlbum), int(SortAdded));
    if (order == m_sort)
        return;
    m_sort = order;
    m_settings.setValue("sort", order);
    emit sortOrderChanged();
    showSelectedTracks();
}

void Backend::selectLibrary(int row) {
    if (m_libraries.rowCount() == 0)
        return;
    row = std::clamp(row, 0, m_libraries.rowCount() - 1);
    if (row == m_selected && m_filter.isEmpty() && m_view == ViewLibrary)
        return;
    m_selected = row;
    if (!m_filter.isEmpty()) {
        m_filter.clear();
        emit filterChanged();
    }
    if (m_view != ViewLibrary) {
        m_view = ViewLibrary;
        emit viewChanged();
    }
    emit selectedLibraryChanged();
    showSelectedTracks();
    m_saveSoon.start();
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
    if (moved && m_view == ViewLibrary)
        showSelectedTracks();
}

void Backend::expandLibrary(int row) {
    const int node = m_libraries.nodeAt(m_selected);
    if (m_libraries.expand(row))
        reselect(node);
    m_saveSoon.start();
}

void Backend::collapseLibrary(int row) {
    const int node = m_libraries.nodeAt(m_selected);
    if (m_libraries.collapse(row))
        reselect(node);
    m_saveSoon.start();
}

void Backend::toggleLibrary(int row) {
    if (m_libraries.isExpanded(row))
        collapseLibrary(row);
    else
        expandLibrary(row);
}

void Backend::revealCurrent() {
    revealPath(m_queue.current());
}

void Backend::revealPath(const QString &path) {
    if (path.isEmpty() || m_libraries.rowCount() == 0)
        return;
    const int node = m_libraries.nodeOfFolder(QFileInfo(path).absolutePath());
    if (node < 0)
        return;
    const int row = m_libraries.reveal(node);
    if (!m_filter.isEmpty()) {
        m_filter.clear();
        emit filterChanged();
    }
    if (m_view != ViewLibrary) {
        m_view = ViewLibrary;
        emit viewChanged();
    }
    m_selected = row;
    emit selectedLibraryChanged();
    showSelectedTracks();
    emit revealed(path);
}

void Backend::setFilter(const QString &filter) {
    if (filter == m_filter)
        return;
    const bool wasSearching = !m_filter.isEmpty();
    m_filter = filter;
    if (filter.isEmpty() || !wasSearching)
        showSelectedTracks();
    else
        m_tracks.setFilter(filter);
    emit filterChanged();
}

// Playing

void Backend::playTrack(int row) {
    const QStringList paths = m_tracks.visiblePaths();
    if (row < 0 || row >= paths.size())
        return;
    // A library's tracks are its own; a search's, the favorites' or what
    // played lately belong to no library to follow.
    const int node = m_libraries.nodeAt(m_selected);
    const bool library = m_view == ViewLibrary && m_filter.isEmpty() && node >= 0;
    m_queue.set(paths, row, m_shuffle, library ? m_libraries.tree()[node].path : QString());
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

void Backend::playLibrary(int row, bool shuffled) {
    playNode(m_libraries.nodeAt(row), shuffled);
}

void Backend::playNode(int node, bool shuffled) {
    if (node < 0)
        return;
    const QStringList paths = sorted(Library::tracks(m_libraries.tree(), node));
    if (paths.isEmpty())
        return;
    if (shuffled)
        setShuffle(true);
    m_queue.set(paths, m_shuffle ? int(QRandomGenerator::global()->bounded(int(paths.size()))) : 0, m_shuffle,
                m_libraries.tree()[node].path);
    startCurrent();
}

void Backend::queueLibrary(int row, bool next) {
    queueNode(m_libraries.nodeAt(row), next);
}

void Backend::queueFolder(const QString &path, bool next) {
    queueNode(nodeOfPath(path), next);
}

void Backend::queueNode(int node, bool next) {
    if (node < 0)
        return;
    const QStringList paths = sorted(Library::tracks(m_libraries.tree(), node));
    if (paths.isEmpty())
        return;
    const bool wasEmpty = m_queue.isEmpty();
    if (next) {
        // Each goes right after the playing track, so the last goes in first.
        for (auto it = paths.rbegin(); it != paths.rend(); ++it)
            m_queue.playNext(*it);
    } else {
        for (const QString &path : paths)
            m_queue.append(path);
    }
    if (wasEmpty)
        cue(0);
    queueChanged();
    emit notice(next ? "play-next" : "queued", int(paths.size()));
}

void Backend::queueTrack(int row, bool next) {
    const QString path = m_tracks.pathAt(row);
    if (path.isEmpty())
        return;
    const bool wasEmpty = m_queue.isEmpty();
    if (next)
        m_queue.playNext(path);
    else
        m_queue.append(path);
    if (wasEmpty)
        cue(0);
    queueChanged();
    emit notice(next ? "play-next" : "queued", 1);
}

void Backend::playFromQueue(int row) {
    if (m_queue.jump(m_queue.position() + row))
        startCurrent();
}

void Backend::removeFromQueue(int row) {
    if (m_queue.remove(m_queue.position() + row))
        queueChanged();
}

void Backend::queueChanged() {
    m_upNext->refresh();
    emit currentChanged();
    m_saveSoon.start();
}

void Backend::queueArrivals() {
    const int node = m_queue.source().isEmpty() ? -1 : nodeOfPath(m_queue.source());
    if (node < 0)
        return;
    const QStringList paths = sorted(Library::tracks(m_libraries.tree(), node));
    if (m_queue.addArrivals(paths, m_shuffle) > 0) {
        m_info->request(paths);
        queueChanged();
    }
}

QMediaPlayer *Backend::makePlayer() {
    auto *player = new QMediaPlayer(this);
    player->setAudioOutput(new QAudioOutput(player));
    // Faster or slower at the same pitch, where this Qt can keep it.
    player->setProperty("pitchCompensation", true);
    player->setPlaybackRate(m_speed);

    // Two players take turns, so each answers only while it is the one
    // playing; the other is loading the next track.
    connect(player, &QMediaPlayer::positionChanged, this, [this, player](qint64 position) {
        if (player != m_player)
            return;
        reachedPosition(position);
    });
    connect(player, &QMediaPlayer::durationChanged, this, [this, player](qint64 duration) {
        if (player != m_player)
            return;
        m_duration = duration;
        m_info->learn(m_loadedPath, duration);
        emit durationChanged();
    });
    connect(player, &QMediaPlayer::mediaStatusChanged, this, [this, player](QMediaPlayer::MediaStatus status) {
        if (player != m_player)
            return;
        if ((status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia) && m_seekOnLoad > 0) {
            player->setPosition(m_seekOnLoad);
            m_seekOnLoad = 0;
        }
        if (status == QMediaPlayer::EndOfMedia)
            trackFinished();
    });
    connect(player, &QMediaPlayer::metaDataChanged, this, [this, player] {
        if (player == m_player)
            readMetaData();
    });
    connect(player, &QMediaPlayer::errorOccurred, this,
            [this, player](QMediaPlayer::Error error, const QString &message) {
                if (error == QMediaPlayer::NoError)
                    return;
                if (player != m_player) {
                    // The next track couldn't load ahead; it's tried again
                    // the ordinary way when its turn comes.
                    m_nextPath.clear();
                    return;
                }
                setProblem("play-failed",
                           QFileInfo(m_queue.current()).fileName() + (message.isEmpty() ? "" : " — " + message));
                setPlaying(false);
            });
    return player;
}

void Backend::ensurePlayer() {
    // Made on the first play, not at launch: Qt Multimedia's FFmpeg backend
    // probes the GPU's decoders when the first player is created, which
    // would slow every launch.
    if (!m_player && m_audio)
        m_player = makePlayer();
}

void Backend::readMetaData() {
    const QMediaMetaData data = m_player->metaData();
    m_title = data.stringValue(QMediaMetaData::Title).trimmed();
    m_artist = data.stringValue(QMediaMetaData::ContributingArtist).trimmed();
    if (m_artist.isEmpty())
        m_artist = data.stringValue(QMediaMetaData::AlbumArtist).trimmed();
    m_album = data.stringValue(QMediaMetaData::AlbumTitle).trimmed();
    // A picture beside the music wins; the one inside the file is for music
    // kept without one.
    if (m_art.isEmpty() || m_art == m_embeddedArt)
        showEmbeddedArt(data.value(QMediaMetaData::CoverArtImage).value<QImage>());
    emit currentChanged();
}

void Backend::prepareNext() {
    if (!m_player || m_repeat == RepeatOne)
        return;
    const QString next = m_queue.peekNext(m_repeat == RepeatAll);
    if (next.isEmpty() || next == m_nextPath || next == m_loadedPath)
        return;
    if (!m_nextPlayer)
        m_nextPlayer = makePlayer();
    m_nextPath = next;
    m_nextPlayer->setSource(QUrl::fromLocalFile(next));
    applyVolume();
}

// Shows the current track without loading it: what a resumed session, or a
// queue that was empty, starts from.
void Backend::rememberPlace(const QString &path, qint64 position) {
    if (path.isEmpty())
        return;
    const qint64 length = std::max<qint64>(m_info->duration(path), path == m_loadedPath ? m_duration : 0);
    m_placeOrder.removeAll(path);
    if (length < longTrack || position < placeMargin || position > length - placeMargin) {
        m_places.remove(path);
        return;
    }
    m_places.insert(path, position);
    m_placeOrder.prepend(path);
    while (m_placeOrder.size() > placesKept)
        m_places.remove(m_placeOrder.takeLast());
}

qint64 Backend::placeIn(const QString &path) const {
    return m_places.value(path, 0);
}

void Backend::cue(qint64 from) {
    // The track being left keeps its place; the one coming starts from its
    // own, unless asked to start elsewhere.
    if (!m_loadedPath.isEmpty() && m_loadedPath != m_queue.current())
        rememberPlace(m_loadedPath, m_position);
    if (from == 0)
        from = placeIn(m_queue.current());
    // A passage and a count belong to the track they were for.
    clearLoop();
    m_title.clear();
    m_artist.clear();
    m_album.clear();
    m_loadedPath.clear();
    m_position = from;
    m_seekOnLoad = from;
    m_duration = std::max<qint64>(0, m_info->duration(m_queue.current()));
    if (m_problem == "play-failed")
        clearProblem();
    setArt(m_queue.isEmpty() ? QString() : Library::trackArt(m_queue.current(), m_libraryPath));
    m_upNext->refresh();
    emit currentChanged();
    emit positionChanged();
    emit durationChanged();
    setPlaying(false);
    m_saveSoon.start();
}

void Backend::startCurrent(qint64 from) {
    if (m_queue.isEmpty()) {
        stop();
        return;
    }
    if (from == 0) {
        from = placeIn(m_queue.current());
        if (from > 0)
            emit notice("resumed", int(from / 1000));
    }
    cue(from);
    const QString path = m_queue.current();
    m_recent.removeAll(path);
    m_recent.prepend(path);
    while (m_recent.size() > 200)
        m_recent.removeLast();
    ensurePlayer();
    if (m_player) {
        if (from == 0 && m_nextPlayer && m_nextPath == path) {
            // Loaded ahead: swap it in, so it starts without a gap.
            std::swap(m_player, m_nextPlayer);
            m_nextPlayer->stop();
            m_nextPath.clear();
            m_seekOnLoad = 0;
            m_player->play();
            if (m_player->duration() > 0) {
                m_duration = m_player->duration();
                emit durationChanged();
            }
            readMetaData();
        } else {
            m_player->setSource(QUrl::fromLocalFile(path));
            m_player->play();
        }
    }
    m_loadedPath = path;
    applyVolume();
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
    if (m_fade.state() == QAbstractAnimation::Running) {
        // Playing again during the fade keeps the music on.
        m_fade.stop();
        m_fadeLevel = 1.0;
        setSleep(0);
    }
    if (m_queue.isEmpty()) {
        playTrack(0);
        return;
    }
    if (m_problem == "play-failed" || m_loadedPath != m_queue.current()) {
        // A track that failed starts over; one only cued loads, from where
        // it was left.
        startCurrent(m_problem == "play-failed" ? 0 : m_position);
        return;
    }
    if (m_player)
        m_player->play();
    applyVolume();
    setPlaying(true);
}

void Backend::pause() {
    if (m_player)
        m_player->pause();
    setPlaying(false);
    m_saveSoon.start();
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
    // Played to its end: next time it starts from the top.
    m_places.remove(m_queue.current());
    m_placeOrder.removeAll(m_queue.current());
    if (m_sleepMinutes == -1) {
        // Asked to stop at the end of this track: ready the next, paused.
        if (m_queue.next(m_repeat != RepeatOff))
            cue(0);
        else
            setPlaying(false);
        setSleep(0);
        emit notice("slept", 0);
        return;
    }
    if (m_loopEnd >= 0) {
        // The passage ran to the end of the track.
        reachedPosition(m_loopEnd);
        if (m_loopEnd >= 0) {
            play();
            return;
        }
    }
    if (m_repeat == RepeatOne) {
        ++m_timesPlayed;
        if (m_repeatTimes == 0 || m_timesPlayed < m_repeatTimes) {
            emit loopChanged();
            seek(0);
            play();
            return;
        }
        // Played as many times as asked: on to the next, as without repeat.
        m_timesPlayed = 0;
        emit loopChanged();
        emit notice("repeat-done", m_repeatTimes);
        if (m_queue.next(false))
            startCurrent();
        else
            setPlaying(false);
    } else if (m_queue.next(m_repeat == RepeatAll)) {
        startCurrent();
    } else {
        // The end of the queue: stop on the last track, ready to play it again.
        setPlaying(false);
        m_position = 0;
        emit positionChanged();
    }
}

void Backend::seek(qint64 milliseconds) {
    if (m_queue.isEmpty())
        return;
    milliseconds = std::max<qint64>(0, m_duration > 0 ? std::min(milliseconds, m_duration) : milliseconds);
    if (m_player && m_loadedPath == m_queue.current())
        m_player->setPosition(milliseconds);
    else
        m_seekOnLoad = milliseconds;
    m_position = milliseconds;
    emit positionChanged();
    emit seeked(milliseconds);
}

void Backend::seekBy(qint64 milliseconds) {
    seek(m_position + milliseconds);
}

// Volume, ReplayGain and settings that stick

double Backend::gainFactor(const QString &path) const {
    if (m_gain == GainOff || path.isEmpty())
        return 1.0;
    const TrackTags tags = m_info->tags(path);
    double db = m_gain == GainAlbum ? tags.albumGain : tags.trackGain;
    if (std::isnan(db))
        db = m_gain == GainAlbum ? tags.trackGain : tags.albumGain;
    if (std::isnan(db))
        return 1.0;
    // Qt can't make a track louder than it is, so a gain above 0 dB stays at 0.
    return std::min(1.0, std::pow(10.0, db / 20.0));
}

void Backend::applyVolume() {
    // The slider moves in steps the ear hears as even, not in raw amplitude.
    const double level = QtAudio::convertVolume(m_volume, QtAudio::LogarithmicVolumeScale,
                                                QtAudio::LinearVolumeScale)
                       * m_fadeLevel;
    if (m_player) {
        m_player->audioOutput()->setVolume(float(level * gainFactor(m_loadedPath)));
        m_player->audioOutput()->setMuted(m_muted);
    }
    if (m_nextPlayer) {
        m_nextPlayer->audioOutput()->setVolume(float(level * gainFactor(m_nextPath)));
        m_nextPlayer->audioOutput()->setMuted(m_muted);
    }
}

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

void Backend::setShuffle(bool shuffle) {
    if (shuffle == m_shuffle)
        return;
    m_shuffle = shuffle;
    m_queue.setShuffle(shuffle);
    m_settings.setValue("shuffle", shuffle);
    emit shuffleChanged();
    queueChanged();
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

void Backend::setReplayGain(int gain) {
    gain = std::clamp(gain, int(GainOff), int(GainAlbum));
    if (gain == m_gain)
        return;
    m_gain = gain;
    m_settings.setValue("replayGain", gain);
    applyVolume();
    emit replayGainChanged();
}

void Backend::setSpeed(double speed) {
    speed = std::clamp(std::round(speed * 100) / 100, slowest, fastest);
    if (qFuzzyCompare(speed, m_speed))
        return;
    m_speed = speed;
    m_settings.setValue("speed", speed);
    for (QMediaPlayer *player : {m_player, m_nextPlayer})
        if (player)
            player->setPlaybackRate(speed);
    emit speedChanged();
    emit notice("speed", int(std::round(speed * 100)));
}

void Backend::changeSpeed(int steps) {
    // From the nearest usual speed, so a speed set from outside still steps.
    qsizetype at = 0;
    for (qsizetype i = 0; i < speedSteps.size(); ++i)
        if (std::abs(speedSteps[i] - m_speed) < std::abs(speedSteps[at] - m_speed))
            at = i;
    // Between two steps, the first one each way is the nearest one past it.
    if (steps > 0 && speedSteps[at] > m_speed + 0.001)
        --steps;
    if (steps < 0 && speedSteps[at] < m_speed - 0.001)
        ++steps;
    setSpeed(speedSteps[std::clamp(at + steps, qsizetype(0), speedSteps.size() - 1)]);
}

void Backend::cycleSpeed() {
    const qsizetype at = speedCycle.indexOf(m_speed);
    setSpeed(speedCycle[at < 0 ? 0 : (at + 1) % speedCycle.size()]);
}

void Backend::reachedPosition(qint64 position) {
    m_position = position;
    emit positionChanged();
    if (m_loopEnd >= 0 && position >= m_loopEnd) {
        ++m_timesPlayed;
        if (m_repeatTimes == 0 || m_timesPlayed < m_repeatTimes) {
            emit loopChanged();
            seek(m_loopStart);
            return;
        }
        // Played as many times as asked: on with the track.
        clearLoop();
        emit notice("loop-done", m_repeatTimes);
    }
    if (m_duration > 0 && m_duration - position < preloadBefore)
        prepareNext();
}

void Backend::markLoop() {
    if (m_queue.isEmpty())
        return;
    if (m_loopStart < 0 || (m_loopEnd < 0 && m_position < m_loopStart + shortestLoop)) {
        // A again, when B would come before it or right on it.
        m_loopStart = m_position;
        m_loopEnd = -1;
        m_timesPlayed = 0;
        emit loopChanged();
        emit notice("loop-start", 0);
    } else if (m_loopEnd < 0) {
        m_loopEnd = m_position;
        m_timesPlayed = 0;
        emit loopChanged();
        emit notice("loop-set", m_repeatTimes);
        seek(m_loopStart);
    } else {
        clearLoop();
        emit notice("loop-cleared", 0);
    }
}

void Backend::clearLoop() {
    if (m_loopStart < 0 && m_loopEnd < 0 && m_timesPlayed == 0)
        return;
    m_loopStart = -1;
    m_loopEnd = -1;
    m_timesPlayed = 0;
    emit loopChanged();
}

void Backend::setRepeatTimes(int times) {
    times = std::max(0, times);
    if (times == m_repeatTimes)
        return;
    m_repeatTimes = times;
    m_settings.setValue("repeatTimes", times);
    // A count already past the new one finishes on this time round.
    emit repeatTimesChanged();
    emit notice("repeat-times", times);
}

void Backend::cycleRepeatTimes() {
    const qsizetype at = timesCycle.indexOf(m_repeatTimes);
    setRepeatTimes(timesCycle[at < 0 ? 0 : (at + 1) % timesCycle.size()]);
}

void Backend::cycleReplayGain() {
    setReplayGain((m_gain + 1) % 3);
    emit notice("gain", m_gain);
}

// The sleep timer

void Backend::setSleep(int minutes) {
    m_sleep.stop();
    if (m_fade.state() == QAbstractAnimation::Running) {
        m_fade.stop();
        m_fadeLevel = 1.0;
        applyVolume();
    }
    m_sleepMinutes = minutes;
    if (minutes > 0) {
        m_sleepEndsAt = QDateTime::currentDateTime().addSecs(minutes * 60);
        // The fade ends when the time is up.
        m_sleep.start(std::max(0, minutes * 60000 - fadeLength));
    } else {
        m_sleepEndsAt = {};
    }
    emit sleepChanged();
}

void Backend::cycleSleep() {
    const int at = int(sleepSteps.indexOf(m_sleepMinutes));
    setSleep(sleepSteps[(at + 1) % sleepSteps.size()]);
    emit notice("sleep", m_sleepMinutes);
}

void Backend::sleepNow() {
    if (!m_playing) {
        setSleep(0);
        return;
    }
    m_fade.start();
}

// Places outside the app

void Backend::showInFolder(const QString &path) {
    const QFileInfo info(path);
    if (info.isDir()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        return;
    }
    // The file manager opens the folder with the file selected; one that
    // doesn't offer that opens the folder.
    QDBusMessage call = QDBusMessage::createMethodCall("org.freedesktop.FileManager1", "/org/freedesktop/FileManager1",
                                                       "org.freedesktop.FileManager1", "ShowItems");
    call << QStringList{QUrl::fromLocalFile(path).toString()} << QString();
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 3000), this);
    const QString folder = info.absolutePath();
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, folder] {
        if (watcher->isError())
            QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
        watcher->deleteLater();
    });
}

void Backend::copyPath(const QString &path) {
    if (auto *clipboard = QGuiApplication::clipboard())
        clipboard->setText(path);
    emit notice("copied", 0);
}

// The session: what's playing and where, and what was open, so the next
// launch picks up where this one left off, paused.

void Backend::saveSession() {
    QJsonObject session;
    session["library"] = m_libraryPath;
    const int node = m_libraries.nodeAt(m_selected);
    if (node >= 0)
        session["selected"] = m_libraries.tree()[node].path;
    else if (m_sessionPending)
        session["selected"] = m_sessionSelected;
    const QSet<QString> expanded = m_sessionPending ? QSet<QString>(m_sessionExpanded.begin(), m_sessionExpanded.end())
                                                    : m_libraries.expandedPaths();
    session["expanded"] = QJsonArray::fromStringList(QStringList(expanded.begin(), expanded.end()));
    session["queue"] = QJsonArray::fromStringList(m_queue.order());
    session["original"] = QJsonArray::fromStringList(m_queue.original());
    session["at"] = m_queue.position();
    session["source"] = m_queue.source();
    session["seen"] = QJsonArray::fromStringList(m_queue.seen());
    session["position"] = double(m_position);
    rememberPlace(m_queue.current(), m_position);
    QJsonObject places;
    for (const QString &path : std::as_const(m_placeOrder))
        places[path] = double(m_places.value(path));
    session["places"] = places;
    session["placeOrder"] = QJsonArray::fromStringList(m_placeOrder);

    m_settings.setValue("recent", m_recent);
    QDir().mkpath(QFileInfo(m_sessionFile).absolutePath());
    QSaveFile file(m_sessionFile);
    file.setDirectWriteFallback(false);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(session).toJson(QJsonDocument::Compact));
        file.commit();
    }
}

void Backend::loadSession() {
    QFile file(m_sessionFile);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject session = QJsonDocument::fromJson(file.readAll()).object();
    if (session.value("library").toString() != m_settings.value("library").toString())
        return;
    const QJsonObject places = session.value("places").toObject();
    for (const QString &path : toStrings(session.value("placeOrder"))) {
        if (places.contains(path) && QFileInfo::exists(path)) {
            m_places.insert(path, qint64(places.value(path).toDouble()));
            m_placeOrder << path;
        }
    }
    m_sessionSelected = session.value("selected").toString();
    m_sessionExpanded = toStrings(session.value("expanded"));
    m_sessionPending = true;

    // Tracks deleted since are left out.
    QStringList queue, original;
    int at = session.value("at").toInt();
    const QStringList saved = toStrings(session.value("queue"));
    for (int i = 0; i < saved.size(); ++i) {
        if (QFileInfo::exists(saved[i]))
            queue << saved[i];
        else if (i < at)
            --at;
    }
    for (const QString &path : toStrings(session.value("original")))
        if (QFileInfo::exists(path))
            original << path;
    if (queue.isEmpty())
        return;
    // A session saved before queues knew their library: one whose tracks
    // all come from one folder came from that folder.
    QString source = session.value("source").toString();
    if (!session.contains("source")) {
        const QString folder = QFileInfo(original.value(0, queue.value(0))).absolutePath();
        const QStringList &all = original.isEmpty() ? queue : original;
        if (std::all_of(all.begin(), all.end(), [&](const QString &path) { return QFileInfo(path).absolutePath() == folder; }))
            source = folder;
    }
    // The position counts only if the track that was playing is still there.
    const QString playing = saved.value(session.value("at").toInt());
    m_queue.restore(queue, original, at, source, toStrings(session.value("seen")));
    cue(m_queue.current() == playing ? qint64(session.value("position").toDouble()) : 0);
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
