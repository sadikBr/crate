#include "queuemodel.h"

#include <QDir>
#include <QFileInfo>

#include "library.h"
#include "playqueue.h"
#include "trackinfo.h"

QueueModel::QueueModel(const PlayQueue *queue, TrackInfo *info, QObject *parent)
    : QAbstractListModel(parent), m_queue(queue), m_info(info) {
    connect(info, &TrackInfo::known, this, &QueueModel::infoKnown);
}

QString QueueModel::pathAt(int row) const {
    return row >= 0 && row < rowCount() ? m_queue->at(m_queue->position() + row) : QString();
}

int QueueModel::rowCount(const QModelIndex &parent) const {
    if (parent.isValid() || m_queue->isEmpty())
        return 0;
    return m_queue->size() - m_queue->position();
}

QVariant QueueModel::data(const QModelIndex &index, int role) const {
    const QString path = m_queue->at(m_queue->position() + index.row());
    if (path.isEmpty())
        return {};
    const TrackTags tags = m_info->tags(path);
    switch (role) {
    case TitleRole:
        return tags.title.isEmpty() ? TrackModel::titleOf(path) : tags.title;
    case SubtitleRole:
        // The artist when the tags name one, or the folder the track is in.
        return tags.artist.isEmpty() ? QFileInfo(QFileInfo(path).absolutePath()).fileName() : tags.artist;
    case PathRole:
        return path;
    case DurationRole:
        return tags.duration;
    case CurrentRole:
        return index.row() == 0;
    }
    return {};
}

QHash<int, QByteArray> QueueModel::roleNames() const {
    return {{TitleRole, "title"}, {SubtitleRole, "subtitle"}, {PathRole, "path"}, {DurationRole, "duration"},
            {CurrentRole, "current"}};
}

void QueueModel::refresh() {
    beginResetModel();
    m_rowsOf.clear();
    for (int row = 0; row < rowCount(); ++row)
        m_rowsOf[m_queue->at(m_queue->position() + row)] << row;
    endResetModel();
    emit countChanged();
}

void QueueModel::infoKnown(const QString &path) {
    for (const int row : m_rowsOf.value(path))
        emit dataChanged(index(row), index(row), {TitleRole, SubtitleRole, DurationRole});
}
