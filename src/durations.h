#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>

class QProcess;

// How long each track is, found with ffprobe a few files at a time in the
// background and kept in a cache file, so a library already seen shows its
// lengths at once. A cached length counts only while the file has the size
// and modification time it had when it was measured.
class Durations : public QObject {
    Q_OBJECT

public:
    // Tests pass a fake ffprobe and a temp cache file.
    explicit Durations(const QString &ffprobe, const QString &cacheFile, QObject *parent = nullptr);
    ~Durations() override;

    // In milliseconds, or -1 while it isn't known.
    qint64 duration(const QString &path) const;
    // Measures these next, in this order, in place of whatever was waiting.
    void request(const QStringList &paths);
    // A length the player found while playing the track.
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
        qint64 milliseconds = -1;
    };

    void load();
    void startMore();
    void finished(QProcess *process, const QString &path);
    void store(const QString &path, qint64 milliseconds);

    QString m_ffprobe;
    QString m_cacheFile;
    QHash<QString, Entry> m_entries;
    // Checked against the file this session; others are measured again.
    QSet<QString> m_checked;
    // Gave no length, so not asked again this session.
    QSet<QString> m_failed;
    QStringList m_waiting;
    QHash<QProcess *, QString> m_running;
    QTimer m_saveSoon;
    bool m_dirty = false;
    bool m_missing = false;
};
