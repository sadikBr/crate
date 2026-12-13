#pragma once

#include <QSet>
#include <QString>
#include <QStringList>

// What plays next: the tracks of the library a track was started from, in
// order or shuffled, plus whatever the user queued. Shuffling keeps the
// playing track where it is and mixes up the rest, so turning it on
// mid-album doesn't jump; turning it off goes back to the library's order,
// queued tracks included where they were added. A queue started from a
// library remembers it, so music that arrives in it later joins the queue.
class PlayQueue {
public:
    // The source is the folder the tracks are all of, when they are.
    void set(const QStringList &tracks, int start, bool shuffle, const QString &source = {});
    void clear();
    void setShuffle(bool shuffle);

    bool isEmpty() const { return m_items.isEmpty(); }
    QString current() const;
    QString at(int index) const { return index >= 0 && index < m_items.size() ? m_items[index] : QString(); }
    int size() const { return int(m_items.size()); }
    int position() const { return m_at; }
    // The tracks in the order they will play.
    QStringList order() const { return m_items; }

    // Moves on, wrapping around to the start when wrap is set; false at the
    // end otherwise, and the queue stays on its last track.
    bool next(bool wrap);
    // False at the start, wrapping when wrap is set.
    bool previous(bool wrap);
    // What next(wrap) would move to, without moving; empty at the end.
    QString peekNext(bool wrap) const;

    // Right after the playing track.
    void playNext(const QString &track);
    // At the end.
    void append(const QString &track);
    // Any but the playing one; false otherwise.
    bool remove(int index);
    bool jump(int index);

    // The library the queue was started from, or empty.
    QString source() const { return m_source; }
    // Adds the source's tracks the queue has never had, given all of them
    // in the library's order: each after the track before it, or, while
    // shuffling, somewhere still to come. Tracks taken out of the queue
    // stay out. Returns how many were added.
    int addArrivals(const QStringList &tracks, bool shuffle);

    // For saving the queue between launches.
    QStringList original() const { return m_original; }
    // Every track of the source the queue has had.
    QStringList seen() const { return QStringList(m_seen.begin(), m_seen.end()); }
    void restore(const QStringList &items, const QStringList &original, int at, const QString &source = {},
                 const QStringList &seen = {});

private:
    void shuffleAfterCurrent();

    QStringList m_items;
    QStringList m_original;
    int m_at = -1;
    QString m_source;
    QSet<QString> m_seen;
};
