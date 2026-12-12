#pragma once

#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QImage>
#include <QObject>
#include <QSettings>
#include <QTimer>

#include "library.h"
#include "playqueue.h"

class Durations;
class FolderPicker;
class QAudioOutput;
class QMediaPlayer;

// The library, the selected sub-library's tracks, and the player.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString libraryPath READ libraryPath NOTIFY libraryChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(LibraryModel *libraries READ libraries CONSTANT)
    Q_PROPERTY(TrackModel *tracks READ tracks CONSTANT)
    Q_PROPERTY(int selectedLibrary READ selectedLibrary WRITE selectLibrary NOTIFY selectedLibraryChanged)
    Q_PROPERTY(QString selectedName READ selectedName NOTIFY selectedLibraryChanged)
    Q_PROPERTY(int selectedTotal READ selectedTotal NOTIFY selectedLibraryChanged)
    // The libraries above the selected one, outermost first.
    Q_PROPERTY(QStringList selectedTrail READ selectedTrail NOTIFY selectedLibraryChanged)
    Q_PROPERTY(int selectedChildren READ selectedChildren NOTIFY selectedLibraryChanged)
    // How long the selected library plays, or -1 until every track is measured.
    Q_PROPERTY(qint64 selectedDuration READ selectedDuration NOTIFY selectedDurationChanged)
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

    // What went wrong, as a code QML words in the current language, and the
    // detail that goes with it (a folder, a file, a message from Qt).
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)
    Q_PROPERTY(QString problemDetail READ problemDetail NOTIFY problemChanged)

public:
    enum Repeat { RepeatOff = 0, RepeatAll = 1, RepeatOne = 2 };
    Q_ENUM(Repeat)

    struct Options {
        // Where the library folder, volume, shuffle and repeat are kept;
        // ~/.config/crate/crate.conf when empty.
        QString settingsPath;
        FolderPicker *picker = nullptr;
        // Tests run without sound: playing then only moves the queue.
        bool audio = true;
        // Where art embedded in a track is written so it has a URL;
        // $XDG_RUNTIME_DIR/crate when empty.
        QString artDirectory;
        // The ffprobe that measures tracks, and where their lengths are
        // cached; ffprobe from PATH and ~/.cache/crate when empty.
        QString ffprobe;
        QString cacheDirectory;
    };

    explicit Backend(QObject *parent = nullptr) : Backend(Options{}, parent) {}
    explicit Backend(const Options &options, QObject *parent = nullptr);
    ~Backend() override;

    QString libraryPath() const { return m_libraryPath; }
    bool scanning() const { return m_scanning; }
    LibraryModel *libraries() { return &m_libraries; }
    TrackModel *tracks() { return &m_tracks; }
    int selectedLibrary() const { return m_selected; }
    QString selectedName() const;
    int selectedTotal() const;
    QStringList selectedTrail() const;
    int selectedChildren() const;
    qint64 selectedDuration() const { return m_selectedDuration; }
    Durations *durations() { return m_durations; }
    QString filter() const { return m_filter; }

    QString currentPath() const { return m_queue.current(); }
    QString currentTitle() const;
    QString currentArtist() const { return m_artist; }
    QString currentAlbum() const { return m_album; }
    QString artUrl() const;
    QString selectedArtUrl() const;
    int queuePosition() const { return m_queue.position(); }
    int queueSize() const { return m_queue.size(); }
    bool playing() const { return m_playing; }
    qint64 position() const { return m_position; }
    qint64 duration() const { return m_duration; }
    double volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    bool shuffle() const { return m_shuffle; }
    int repeat() const { return m_repeat; }
    QString problem() const { return m_problem; }
    QString problemDetail() const { return m_problemDetail; }

    const PlayQueue &queue() const { return m_queue; }

    // Opens the folder as the library and remembers it. The scan runs on a
    // worker thread; scanning goes false when the tree is in.
    Q_INVOKABLE void openLibrary(const QString &path);
    Q_INVOKABLE void chooseLibrary();
    Q_INVOKABLE void rescan();

    Q_INVOKABLE void selectLibrary(int row);
    Q_INVOKABLE void expandLibrary(int row);
    Q_INVOKABLE void collapseLibrary(int row);
    Q_INVOKABLE void toggleLibrary(int row);
    void setFilter(const QString &filter);

    // Plays the track at this row of the track list, queueing the rest of
    // what the list shows.
    Q_INVOKABLE void playTrack(int row);
    // Everything the list shows, from the top, or from anywhere when shuffled.
    Q_INVOKABLE void playAll();
    Q_INVOKABLE void shuffleAll();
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
    Q_INVOKABLE void clearProblem();
    void setVolume(double volume);
    void setMuted(bool muted);
    void setShuffle(bool shuffle);
    void setRepeat(int repeat);

    // The current track reached its end.
    void trackFinished();

signals:
    void libraryChanged();
    void scanningChanged();
    void selectedLibraryChanged();
    void filterChanged();
    void currentChanged();
    void playingChanged();
    void positionChanged();
    void durationChanged();
    void volumeChanged();
    void shuffleChanged();
    void repeatChanged();
    void problemChanged();
    // A seek the user asked for, rather than playback moving on; MPRIS
    // reports these.
    void seeked(qint64 position);
    void raiseRequested();
    void artChanged();
    void selectedArtChanged();
    void selectedDurationChanged();

private:
    void scanFinished();
    void watchTree();
    void showSelectedTracks();
    void reselect(int node);
    void startCurrent();
    void setPlaying(bool playing);
    void setProblem(const QString &problem, const QString &detail = {});
    void ensurePlayer();
    void applyVolume();
    void setArt(const QString &path);
    void showEmbeddedArt(const QImage &image);

    QSettings m_settings;
    FolderPicker *m_picker = nullptr;
    bool m_audio = true;

    QString m_libraryPath;
    bool m_scanning = false;
    QFutureWatcher<ScanResult> m_scan;
    QFileSystemWatcher m_watcher;
    QTimer m_rescanSoon;
    LibraryModel m_libraries;
    TrackModel m_tracks;
    int m_selected = -1;
    QString m_filter;

    PlayQueue m_queue;
    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_output = nullptr;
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
    QString m_problem;
    QString m_problemDetail;

    QString m_artDirectory;
    QString m_art;
    QString m_embeddedArt;
    int m_embeddedCount = 0;
    QString m_selectedArt;

    Durations *m_durations = nullptr;
    qint64 m_selectedDuration = -1;
    // Totals the library's length once a burst of lengths has come in.
    QTimer m_totalSoon;
    void updateTotal();
};
