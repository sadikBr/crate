#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>

class QProcess;

// The picture embedded in a track, written out as a small JPEG so a folder
// with no cover file beside its music can show one. Pictures are taken with
// ffmpeg, a couple of files at a time in the background, and kept in a cache
// folder under a name made from the track's path, size and modification
// time, so each is taken once; a track without one leaves a marker so it
// isn't asked again until it changes.
class EmbeddedCovers : public QObject {
    Q_OBJECT

public:
    // Tests pass a fake ffmpeg and a temp folder.
    explicit EmbeddedCovers(const QString &ffmpeg, const QString &directory, QObject *parent = nullptr);
    ~EmbeddedCovers() override;

    // The picture's file once it has been taken; until then empty, and the
    // track is put in line, so found() follows if it has one.
    QString cover(const QString &track);
    bool busy() const { return !m_waiting.isEmpty() || !m_running.isEmpty(); }

signals:
    void found(const QString &track);

private:
    enum class State { Unknown, Taken, None };

    QString fileFor(const QString &track) const;
    State state(const QString &file) const;
    void startMore();
    void finished(QProcess *process);

    QString m_ffmpeg;
    QString m_directory;
    QStringList m_waiting;
    QHash<QProcess *, QString> m_running;
    // Already in line, or gave nothing, this session.
    QSet<QString> m_asked;
    bool m_missing = false;
};
