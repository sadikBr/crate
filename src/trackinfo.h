#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>

#include <cmath>

class QProcess;

// What a track's tags say: its length, title, artist, album, its place on
// the album, and its ReplayGain.
struct TrackTags {
    qint64 duration = -1; // milliseconds
    QString title;
    QString artist;
    QString album;
    int track = 0;
    int disc = 0;
    // Decibels to bring the track, or its whole album, to a common loudness;
    // NaN when the file doesn't say.
    double trackGain = std::nan("");
    double albumGain = std::nan("");

    // Reads ffprobe's JSON: the format's duration and tags, and the first
    // audio stream's tags, where Ogg and Opus keep theirs.
    static TrackTags fromProbe(const QByteArray &json);
};

// Reads every track's tags with ffprobe, a few files at a time in the
// background, and keeps them in a cache file, so a library already seen
// shows its titles and lengths at once. A cached entry counts only while the
// file has the size and modification time it had when it was read.
class TrackInfo : public QObject {
    Q_OBJECT

public:
    // Tests pass a fake ffprobe and a temp cache file.
    explicit TrackInfo(const QString &ffprobe, const QString &cacheFile, QObject *parent = nullptr);
    ~TrackInfo() override;

    // Empty tags (a duration of -1) while they aren't known.
    TrackTags tags(const QString &path) const;
    bool isKnown(const QString &path) const { return m_entries.contains(path) && m_entries[path].probed; }
    qint64 duration(const QString &path) const;
    // Reads these next, in this order, in place of whatever was waiting.
    void request(const QStringList &paths);
    // A length the player found while playing a track not read yet.
    void learn(const QString &path, qint64 milliseconds);
    // Writes the cache now rather than after the next pause in results.
    void save();
    bool busy() const { return !m_waiting.isEmpty() || !m_running.isEmpty(); }

signals:
    void known(const QString &path);
    // ffprobe couldn't be started at all.
    void missingTool();

private:
    struct Entry {
        qint64 size = 0;
        qint64 modified = 0;
        bool probed = false;
        TrackTags tags;
    };

    void load();
    void startMore();
    void finished(QProcess *process, const QString &path);
    void store(const QString &path, const TrackTags &tags, bool probed);

    QString m_ffprobe;
    QString m_cacheFile;
    QHash<QString, Entry> m_entries;
    // Checked against the file this session; others are read again.
    QSet<QString> m_checked;
    // Gave nothing, so not asked again this session.
    QSet<QString> m_failed;
    QStringList m_waiting;
    QHash<QProcess *, QString> m_running;
    QTimer m_saveSoon;
    bool m_dirty = false;
    bool m_missing = false;
};
