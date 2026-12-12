#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// What plays next: the tracks of the library a track was started from, in
// order or shuffled. Shuffling keeps the playing track where it is and mixes
// up the rest, so turning it on mid-album doesn't jump.
class PlayQueue {
public:
    void set(const QStringList &tracks, int start, bool shuffle);
    void clear();
    void setShuffle(bool shuffle);

    bool isEmpty() const { return m_order.isEmpty(); }
    QString current() const;
    int size() const { return int(m_order.size()); }
    int position() const { return m_at; }
    // The tracks in the order they will play.
    QStringList order() const;

    // Moves on, wrapping around to the start when wrap is set; false at the
    // end otherwise, and the queue stays on its last track.
    bool next(bool wrap);
    // False at the start, wrapping when wrap is set.
    bool previous(bool wrap);

private:
    void shuffleAfterCurrent();

    QStringList m_tracks;
    QList<int> m_order;
    int m_at = -1;
};
