#pragma once

#include <QAbstractListModel>
#include <QHash>

class PlayQueue;
class TrackInfo;

// What's playing and what comes after it, for the Up Next panel. Row 0 is
// the playing track; a row's place in the whole queue is position + row.
class QueueModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { TitleRole = Qt::UserRole + 1, SubtitleRole, PathRole, DurationRole, CurrentRole };

    QueueModel(const PlayQueue *queue, TrackInfo *info, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    Q_INVOKABLE QString pathAt(int row) const;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // After anything changes the queue.
    void refresh();

signals:
    void countChanged();

private:
    void infoKnown(const QString &path);

    const PlayQueue *m_queue;
    TrackInfo *m_info;
    QHash<QString, QList<int>> m_rowsOf;
};
