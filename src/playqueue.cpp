#include "playqueue.h"

#include <QRandomGenerator>

#include <algorithm>

void PlayQueue::set(const QStringList &tracks, int start, bool shuffle) {
    m_items = tracks;
    m_original = tracks;
    m_at = tracks.isEmpty() ? -1 : std::clamp(start, 0, int(tracks.size()) - 1);
    if (shuffle && m_at >= 0) {
        // The chosen track plays first, then the rest in a random order.
        m_items.move(m_at, 0);
        m_at = 0;
        shuffleAfterCurrent();
    }
}

void PlayQueue::clear() {
    m_items.clear();
    m_original.clear();
    m_at = -1;
}

void PlayQueue::setShuffle(bool shuffle) {
    if (m_at < 0)
        return;
    if (shuffle) {
        shuffleAfterCurrent();
    } else {
        // Back to the library's order, carrying on from where the playing
        // track is in it.
        const QString playing = current();
        m_items = m_original;
        m_at = std::max(0, int(m_items.indexOf(playing)));
    }
}

void PlayQueue::shuffleAfterCurrent() {
    auto *random = QRandomGenerator::global();
    for (int i = int(m_items.size()) - 1; i > m_at + 1; --i)
        m_items.swapItemsAt(i, m_at + 1 + random->bounded(i - m_at));
}

QString PlayQueue::current() const {
    return at(m_at);
}

bool PlayQueue::next(bool wrap) {
    if (m_at < 0)
        return false;
    if (m_at + 1 < m_items.size()) {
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
    m_at = int(m_items.size()) - 1;
    return true;
}

QString PlayQueue::peekNext(bool wrap) const {
    if (m_at < 0)
        return {};
    if (m_at + 1 < m_items.size())
        return m_items[m_at + 1];
    return wrap ? m_items.first() : QString();
}

void PlayQueue::playNext(const QString &track) {
    if (m_at < 0) {
        set({track}, 0, false);
        return;
    }
    m_items.insert(m_at + 1, track);
    const int inOriginal = int(m_original.indexOf(current()));
    m_original.insert(inOriginal < 0 ? m_original.size() : inOriginal + 1, track);
}

void PlayQueue::append(const QString &track) {
    if (m_at < 0) {
        set({track}, 0, false);
        return;
    }
    m_items.append(track);
    m_original.append(track);
}

bool PlayQueue::remove(int index) {
    if (index < 0 || index >= m_items.size() || index == m_at)
        return false;
    const int inOriginal = int(m_original.indexOf(m_items[index]));
    if (inOriginal >= 0)
        m_original.removeAt(inOriginal);
    m_items.removeAt(index);
    if (index < m_at)
        --m_at;
    return true;
}

bool PlayQueue::jump(int index) {
    if (index < 0 || index >= m_items.size())
        return false;
    m_at = index;
    return true;
}

void PlayQueue::restore(const QStringList &items, const QStringList &original, int at) {
    m_items = items;
    m_original = original.isEmpty() ? items : original;
    m_at = items.isEmpty() ? -1 : std::clamp(at, 0, int(items.size()) - 1);
}
