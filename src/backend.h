#pragma once

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QImage>
#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QVariantAnimation>

#include "library.h"
#include "playqueue.h"
#include "queuemodel.h"

class FolderPicker;
class QAudioOutput;
class QMediaPlayer;
class TrackInfo;
class EmbeddedCovers;

// The library, the selected sub-library's tracks, the queue, and the player.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString libraryPath READ libraryPath NOTIFY libraryChanged)
    Q_PROPERTY(QString libraryName READ libraryName NOTIFY libraryChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(LibraryModel *libraries READ libraries CONSTANT)
    Q_PROPERTY(TrackModel *tracks READ tracks CONSTANT)
    Q_PROPERTY(QueueModel *upNext READ upNext CONSTANT)
    Q_PROPERTY(int selectedLibrary READ selectedLibrary WRITE selectLibrary NOTIFY selectedLibraryChanged)
    Q_PROPERTY(QString selectedName READ selectedName NOTIFY selectedLibraryChanged)
    Q_PROPERTY(QString selectedPath READ selectedPath NOTIFY selectedLibraryChanged)
    Q_PROPERTY(int selectedTotal READ selectedTotal NOTIFY selectedLibraryChanged)
    // The libraries above the selected one, outermost first.
    Q_PROPERTY(QStringList selectedTrail READ selectedTrail NOTIFY selectedLibraryChanged)
    Q_PROPERTY(int selectedChildren READ selectedChildren NOTIFY selectedLibraryChanged)
    // How long the selected library plays, or -1 until every track is measured.
    Q_PROPERTY(qint64 selectedDuration READ selectedDuration NOTIFY selectedDurationChanged)
    // What the page shows: a library, the favorites, or what played lately.
    Q_PROPERTY(int view READ view NOTIFY viewChanged)
    // The libraries the page shows as cards above its tracks: a library's
    // own, the favorite ones, or those played lately. Each is a map of name,
    // path, art and count.
    Q_PROPERTY(QVariantList cards READ cards NOTIFY cardsChanged)
    // Tracks and libraries starred, most recent first.
    Q_PROPERTY(QStringList favorites READ favorites NOTIFY favoritesChanged)
    Q_PROPERTY(int sortOrder READ sortOrder WRITE setSortOrder NOTIFY sortOrderChanged)
    // While it isn't empty, the track list searches the whole library.
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)

    Q_PROPERTY(QString currentPath READ currentPath NOTIFY currentChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY currentChanged)
    Q_PROPERTY(QString currentArtist READ currentArtist NOTIFY currentChanged)
    Q_PROPERTY(QString currentAlbum READ currentAlbum NOTIFY currentChanged)
    // Pictures as URLs QML can show and MPRIS can hand on; empty when none.
    Q_PROPERTY(QString artUrl READ artUrl NOTIFY artChanged)
    Q_PROPERTY(QString selectedArtUrl READ selectedArtUrl NOTIFY selectedArtChanged)
    Q_PROPERTY(int queuePosition READ queuePosition NOTIFY currentChanged)
    Q_PROPERTY(int queueSize READ queueSize NOTIFY currentChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(qint64 position READ position NOTIFY positionChanged)
    Q_PROPERTY(qint64 duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY volumeChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY shuffleChanged)
    Q_PROPERTY(int repeat READ repeat WRITE setRepeat NOTIFY repeatChanged)
    Q_PROPERTY(int replayGain READ replayGain WRITE setReplayGain NOTIFY replayGainChanged)
    // How fast it plays: 1 is as recorded, from half to twice as fast.
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)
    // A passage of the track playing over and over, from A to B, in
    // milliseconds; -1 while unmarked.
    Q_PROPERTY(qint64 loopStart READ loopStart NOTIFY loopChanged)
    Q_PROPERTY(qint64 loopEnd READ loopEnd NOTIFY loopChanged)
    // How many times "repeat this track" and the passage play, 0 for no end,
    // and how many times they have so far.
    Q_PROPERTY(int repeatTimes READ repeatTimes WRITE setRepeatTimes NOTIFY repeatTimesChanged)
    Q_PROPERTY(int timesPlayed READ timesPlayed NOTIFY loopChanged)
    // 0 when off, -1 to stop at the end of the track, or the minutes chosen.
    Q_PROPERTY(int sleepMinutes READ sleepMinutes NOTIFY sleepChanged)
    Q_PROPERTY(QDateTime sleepEndsAt READ sleepEndsAt NOTIFY sleepChanged)

    // What went wrong, as a code QML words in the current language, and the
    // detail that goes with it (a folder, a file, a message from Qt).
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)
    Q_PROPERTY(QString problemDetail READ problemDetail NOTIFY problemChanged)

public:
    enum Repeat { RepeatOff = 0, RepeatAll = 1, RepeatOne = 2 };
    Q_ENUM(Repeat)
    enum Gain { GainOff = 0, GainTrack = 1, GainAlbum = 2 };
    Q_ENUM(Gain)
    enum View { ViewLibrary = 0, ViewFavorites = 1, ViewRecent = 2 };
    Q_ENUM(View)
    enum Sort { SortAlbum = 0, SortTitle = 1, SortLength = 2, SortAdded = 3 };
    Q_ENUM(Sort)

    struct Options {
        // Where the library folder and the other settings are kept, with the
        // session beside it; ~/.config/crate/crate.conf when empty.
        QString settingsPath;
        FolderPicker *picker = nullptr;
        // Tests run without sound: playing then only moves the queue.
        bool audio = true;
        // Where art embedded in a track is written so it has a URL;
        // $XDG_RUNTIME_DIR/crate when empty.
        QString artDirectory;
        // The ffprobe that reads tags, and where they are cached; ffprobe
        // from PATH and ~/.cache/crate when empty.
        QString ffprobe;
        QString cacheDirectory;
        // The ffmpeg that takes the pictures embedded in tracks, for
        // libraries with no picture file; the one beside ffprobe, or from
        // PATH, when empty.
        QString ffmpeg;
    };

    explicit Backend(QObject *parent = nullptr) : Backend(Options{}, parent) {}
    explicit Backend(const Options &options, QObject *parent = nullptr);
    ~Backend() override;

    QString libraryPath() const { return m_libraryPath; }
    QString libraryName() const;
    bool scanning() const { return m_scanning; }
    LibraryModel *libraries() { return &m_libraries; }
    TrackModel *tracks() { return &m_tracks; }
    QueueModel *upNext() { return m_upNext; }
    TrackInfo *info() { return m_info; }
    EmbeddedCovers *covers() { return m_covers; }
    int selectedLibrary() const { return m_selected; }
    QString selectedName() const;
    QString selectedPath() const;
    int selectedTotal() const;
    QStringList selectedTrail() const;
    int selectedChildren() const;
    qint64 selectedDuration() const { return m_selectedDuration; }
    QString filter() const { return m_filter; }
    int view() const { return m_view; }
    QVariantList cards() const { return m_cards; }
    QStringList favorites() const { return m_favorites; }
    QStringList recent() const { return m_recent; }
    int sortOrder() const { return m_sort; }

    QString currentPath() const { return m_queue.current(); }
    QString currentTitle() const;
    QString currentArtist() const;
    QString currentAlbum() const;
    QString artUrl() const;
    QString selectedArtUrl() const;
    int queuePosition() const { return m_queue.position(); }
    int queueSize() const { return m_queue.size(); }
    const PlayQueue &queue() const { return m_queue; }
    bool playing() const { return m_playing; }
    qint64 position() const { return m_position; }
    qint64 duration() const { return m_duration; }
    double volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    bool shuffle() const { return m_shuffle; }
    int repeat() const { return m_repeat; }
    int replayGain() const { return m_gain; }
    double speed() const { return m_speed; }
    qint64 loopStart() const { return m_loopStart; }
    qint64 loopEnd() const { return m_loopEnd; }
    int repeatTimes() const { return m_repeatTimes; }
    int timesPlayed() const { return m_timesPlayed; }
    static constexpr double slowest = 0.5;
    static constexpr double fastest = 2.0;
    int sleepMinutes() const { return m_sleepMinutes; }
    QDateTime sleepEndsAt() const { return m_sleepEndsAt; }
    QString problem() const { return m_problem; }
    QString problemDetail() const { return m_problemDetail; }
    // The factor the volume is scaled by for this track's ReplayGain.
    double gainFactor(const QString &path) const;

    // Opens the folder as the library and remembers it. The scan runs on a
    // worker thread; scanning goes false when the tree is in.
    Q_INVOKABLE void openLibrary(const QString &path);
    Q_INVOKABLE void chooseLibrary();
    Q_INVOKABLE void rescan();

    Q_INVOKABLE void selectLibrary(int row);
    Q_INVOKABLE void expandLibrary(int row);
    Q_INVOKABLE void collapseLibrary(int row);
    Q_INVOKABLE void toggleLibrary(int row);
    // Selects the library the playing track, or any track, is in, opening
    // the tree to it; revealed tells the window which track to land on.
    Q_INVOKABLE void revealCurrent();
    Q_INVOKABLE void revealPath(const QString &path);
    void setFilter(const QString &filter);
    Q_INVOKABLE void showFavorites();
    Q_INVOKABLE void showRecent();
    // Selects a library by its folder, opening the tree to it.
    Q_INVOKABLE void selectFolder(const QString &path);
    Q_INVOKABLE void playFolder(const QString &path, bool shuffled);
    Q_INVOKABLE void queueFolder(const QString &path, bool next);
    // Stars a track or a library, or takes its star away.
    Q_INVOKABLE void toggleFavorite(const QString &path);
    void setSortOrder(int order);

    // Plays the track at this row of the track list, queueing the rest of
    // what the list shows.
    Q_INVOKABLE void playTrack(int row);
    // Everything the list shows, from the top, or from anywhere when shuffled.
    Q_INVOKABLE void playAll();
    Q_INVOKABLE void shuffleAll();
    // A library row's tracks, played now, or queued.
    Q_INVOKABLE void playLibrary(int row, bool shuffled);
    Q_INVOKABLE void queueLibrary(int row, bool next);
    // A track row, played after the current one, or at the end.
    Q_INVOKABLE void queueTrack(int row, bool next);
    // Rows of the Up Next list: 0 is the playing track.
    Q_INVOKABLE void playFromQueue(int row);
    Q_INVOKABLE void removeFromQueue(int row);

    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seek(qint64 milliseconds);
    Q_INVOKABLE void seekBy(qint64 milliseconds);
    Q_INVOKABLE void changeVolume(double by);
    Q_INVOKABLE void cycleRepeat();
    Q_INVOKABLE void cycleReplayGain();
    // A step slower or faster through the usual speeds, by steps of -1 or 1.
    Q_INVOKABLE void changeSpeed(int steps);
    // Through 1, 1.25, 1.5, 2 and 0.75, back to 1.
    Q_INVOKABLE void cycleSpeed();
    // Marks A where the track is, then B, then lets the passage go.
    Q_INVOKABLE void markLoop();
    Q_INVOKABLE void clearLoop();
    // Through no end, 2, 3, 5, 7 and 10 times.
    Q_INVOKABLE void cycleRepeatTimes();
    // Where playback has got to: the player says, and tests stand in for it.
    void reachedPosition(qint64 position);
    // Off, 15, 30, 45, 60 minutes, the end of this track, and off again.
    Q_INVOKABLE void cycleSleep();
    Q_INVOKABLE void setSleep(int minutes);
    Q_INVOKABLE void clearProblem();

    Q_INVOKABLE void showInFolder(const QString &path);
    Q_INVOKABLE void copyPath(const QString &path);

    void setVolume(double volume);
    void setMuted(bool muted);
    void setShuffle(bool shuffle);
    void setRepeat(int repeat);
    void setReplayGain(int gain);
    void setSpeed(double speed);
    void setRepeatTimes(int times);

    // The current track reached its end.
    void trackFinished();
    // Writes what's playing and where, for the next launch.
    void saveSession();

signals:
    void libraryChanged();
    void scanningChanged();
    void selectedLibraryChanged();
    void filterChanged();
    void viewChanged();
    void cardsChanged();
    void favoritesChanged();
    void sortOrderChanged();
    void currentChanged();
    void playingChanged();
    void positionChanged();
    void durationChanged();
    void volumeChanged();
    void shuffleChanged();
    void repeatChanged();
    void replayGainChanged();
    void speedChanged();
    void loopChanged();
    void repeatTimesChanged();
    void sleepChanged();
    void problemChanged();
    // A seek the user asked for, rather than playback moving on; MPRIS
    // reports these.
    void seeked(qint64 position);
    void raiseRequested();
    void revealed(const QString &path);
    void artChanged();
    void selectedArtChanged();
    void selectedDurationChanged();
    // Something done that has nothing else to show it, for a brief note:
    // queued, play-next, copied, sleep, gain, slept, resumed (in seconds),
    // speed (in hundredths), loop-start, loop-set, loop-cleared, loop-done,
    // repeat-times (0 for no end), repeat-done.
    void notice(const QString &kind, int count);

private:
    void scanFinished();
    void showSelectedTracks();
    // A library's picture, its first track's embedded one when it has no file.
    QString artOf(int node);
    void refreshCovers();
    void setView(int view);
    // The node of exactly this folder, or -1.
    int nodeOfPath(const QString &path) const;
    void playNode(int node, bool shuffled);
    void queueNode(int node, bool next);
    // The tracks in the order the list is sorted by.
    QStringList sorted(const QStringList &paths) const;
    void reselect(int node);
    void cue(qint64 from);
    void startCurrent(qint64 from = 0);
    void setPlaying(bool playing);
    void setProblem(const QString &problem, const QString &detail = {});
    QMediaPlayer *makePlayer();
    void ensurePlayer();
    void readMetaData();
    void prepareNext();
    void applyVolume();
    void setArt(const QString &path);
    void showEmbeddedArt(const QImage &image);
    void updateTotal();
    void queueChanged();
    // Music that arrived in the library the queue was started from joins it.
    void queueArrivals();
    void loadSession();
    void sleepNow();
    // Long tracks pick up where they were left: a recitation, an audiobook
    // chapter, a mix. Remembered when one is left partway, forgotten when
    // it plays to its end.
    void rememberPlace(const QString &path, qint64 position);
    qint64 placeIn(const QString &path) const;

    QSettings m_settings;
    QString m_sessionFile;
    FolderPicker *m_picker = nullptr;
    bool m_audio = true;
    TrackInfo *m_info = nullptr;
    EmbeddedCovers *m_covers = nullptr;

    QString m_libraryPath;
    bool m_scanning = false;
    QFutureWatcher<ScanResult> m_scan;
    QFileSystemWatcher m_watcher;
    QTimer m_rescanSoon;
    LibraryModel m_libraries;
    TrackModel m_tracks;
    int m_selected = -1;
    QString m_filter;
    int m_view = ViewLibrary;
    QVariantList m_cards;
    QStringList m_favorites;
    // Tracks played, most recent first.
    QStringList m_recent;
    int m_sort = SortAlbum;
    qint64 m_selectedDuration = -1;
    // Totals the library's length once a burst of lengths has come in.
    QTimer m_totalSoon;
    QTimer m_coversSoon;
    QString m_selectedArt;

    PlayQueue m_queue;
    QueueModel *m_upNext = nullptr;
    QMediaPlayer *m_player = nullptr;
    // The track after this one, loaded ahead so it starts the moment this
    // one ends.
    QMediaPlayer *m_nextPlayer = nullptr;
    QString m_nextPath;
    // The track the player holds, and where to start it once it has loaded.
    QString m_loadedPath;
    qint64 m_seekOnLoad = 0;
    bool m_playing = false;
    qint64 m_position = 0;
    qint64 m_duration = 0;
    QString m_title;
    QString m_artist;
    QString m_album;
    double m_volume = 0.8;
    bool m_muted = false;
    bool m_shuffle = false;
    int m_repeat = RepeatOff;
    int m_gain = GainOff;
    double m_speed = 1.0;
    qint64 m_loopStart = -1;
    qint64 m_loopEnd = -1;
    int m_repeatTimes = 0;
    int m_timesPlayed = 0;
    QString m_problem;
    QString m_problemDetail;

    QString m_artDirectory;
    QString m_art;
    QString m_embeddedArt;
    int m_embeddedCount = 0;

    // The session read at launch, applied to the tree once it is scanned.
    QString m_sessionSelected;
    QStringList m_sessionExpanded;
    bool m_sessionPending = false;
    QTimer m_saveSoon;
    // Where each long track was left, most recently left first.
    QHash<QString, qint64> m_places;
    QStringList m_placeOrder;

    int m_sleepMinutes = 0;
    QDateTime m_sleepEndsAt;
    QTimer m_sleep;
    // Fades the music out over the last seconds before sleep pauses it.
    QVariantAnimation m_fade;
    double m_fadeLevel = 1.0;
};
