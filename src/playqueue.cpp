#include "playqueue.h"

#include <QRandomGenerator>

#include <algorithm>
#include <numeric>

void PlayQueue::set(const QStringList &tracks, int start, bool shuffle) {
    m_tracks = tracks;
    m_order.resize(tracks.size());
    std::iota(m_order.begin(), m_order.end(), 0);
    m_at = tracks.isEmpty() ? -1 : std::clamp(start, 0, int(tracks.size()) - 1);
    if (shuffle && m_at >= 0) {
        // The chosen track plays first, then the rest in a random order.
        m_order.move(m_at, 0);
        m_at = 0;
        shuffleAfterCurrent();
    }
}

void PlayQueue::clear() {
    m_tracks.clear();
    m_order.clear();
    m_at = -1;
}

void PlayQueue::setShuffle(bool shuffle) {
    if (m_at < 0)
        return;
    const int playing = m_order[m_at];
    if (shuffle) {
        shuffleAfterCurrent();
    } else {
        // Back to the library's order, carrying on from where the playing
        // track is in it.
        std::iota(m_order.begin(), m_order.end(), 0);
        m_at = playing;
    }
}

void PlayQueue::shuffleAfterCurrent() {
    auto *random = QRandomGenerator::global();
    for (int i = int(m_order.size()) - 1; i > m_at + 1; --i)
        std::swap(m_order[i], m_order[m_at + 1 + random->bounded(i - m_at)]);
}

QString PlayQueue::current() const {
    return m_at >= 0 ? m_tracks[m_order[m_at]] : QString();
}

QStringList PlayQueue::order() const {
    QStringList tracks;
    for (const int i : m_order)
        tracks << m_tracks[i];
    return tracks;
}

bool PlayQueue::next(bool wrap) {
    if (m_at < 0)
        return false;
    if (m_at + 1 < m_order.size()) {
        ++m_at;
        return true;
    }
    if (!wrap)
        return false;
    m_at = 0;
    return true;
}

bool PlayQueue::previous(bool wrap) {
    if (m_at < 0)
        return false;
    if (m_at > 0) {
        --m_at;
        return true;
    }
    if (!wrap)
        return false;
    m_at = int(m_order.size()) - 1;
    return true;
}
