#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

// One folder of the library. The folder the user picks is the root library,
// and every folder inside it that holds audio, directly or further down, is a
// sub-library. A library's tracks are its own files and then every
// sub-library's, depth first.
struct LibraryNode {
    QString name;
    QString path;        // absolute
    QStringList files;   // absolute paths of the audio directly inside, in natural order
    QList<int> children; // indices into the tree, in natural order
    int parent = -1;
    int depth = 0;
    int total = 0;       // audio here and in every sub-library
};

// The root is index 0; an empty tree means the folder couldn't be read.
using LibraryTree = QList<LibraryNode>;

struct ScanResult {
    QString root;
    LibraryTree tree;
    QStringList folders;
};

namespace Library {
bool isAudio(const QString &fileName);
// Walks the folder on whatever thread calls it. Hidden folders and files are
// skipped, and a folder with no audio anywhere below it is left out, so cover
// art and scans folders don't clutter the tree.
// Every folder it walked goes into folders, kept or not, so a watcher can
// see audio arrive in one that had none.
LibraryTree scan(const QString &root, QStringList *folders = nullptr);
QStringList tracks(const LibraryTree &tree, int node);

// The picture for a folder's music: cover, folder, front or album art beside
// it, then in an Artwork, Scans or Covers folder inside it, then any image
// beside it. Empty when there is none.
QString folderArt(const QString &folder);
// A track's picture: its folder's, or its parent's when it sits in a disc
// folder of an album, as long as that is still inside the library.
QString trackArt(const QString &track, const QString &libraryRoot);
// A library's picture: its own folder's, or the first one in its
// sub-libraries, looking at no more than a few dozen folders.
QString libraryArt(const LibraryTree &tree, int node);
} // namespace Library

// The tree as a flat list of the rows that are showing: a row's sub-libraries
// show while it is expanded.
class LibraryModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { NameRole = Qt::UserRole + 1, DepthRole, CountRole, HasChildrenRole, ExpandedRole, PathRole };

    explicit LibraryModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Keeps the folders that were expanded open; the root starts open.
    void setTree(const LibraryTree &tree, const QSet<QString> &expanded = {});
    const LibraryTree &tree() const { return m_tree; }
    QSet<QString> expandedPaths() const;

    int nodeAt(int row) const { return row >= 0 && row < m_rows.size() ? m_rows[row] : -1; }
    int rowOf(int node) const { return m_rows.indexOf(node); }
    // The row the node shows in, or the nearest ancestor's when it is hidden.
    int visibleRowOf(int node) const;
    int rowOfPath(const QString &path) const;

    bool expand(int row);
    bool collapse(int row);

    // For the keyboard: Left goes up to the parent, Right opens a folder.
    Q_INVOKABLE int parentRow(int row) const;
    Q_INVOKABLE bool isExpanded(int row) const;
    Q_INVOKABLE bool hasChildrenAt(int row) const;

signals:
    void countChanged();

private:
    QList<int> visibleBelow(int node) const;

    LibraryTree m_tree;
    QList<bool> m_expanded;
    QList<int> m_rows;
};

class Durations;

// The tracks of the selected library, narrowed by a filter as the user types.
class TrackModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { TitleRole = Qt::UserRole + 1, FolderRole, PathRole, NumberRole, DurationRole };

    explicit TrackModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}

    // Where the lengths come from; a row's length shows once it's known.
    void setDurations(Durations *durations);
    // The length of every track listed, or -1 until all of them are known.
    qint64 totalDuration() const;
    QStringList paths() const { return m_paths; }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setTracks(const QString &base, const QStringList &paths);
    void setFilter(const QString &filter);
    QString pathAt(int row) const;
    Q_INVOKABLE int rowOfPath(const QString &path) const;
    // Every track that is showing, in order: what plays when one of them does.
    QStringList visiblePaths() const;
    static QString titleOf(const QString &path);

signals:
    void countChanged();

private:
    void refilter();
    void durationKnown(const QString &path);

    Durations *m_durations = nullptr;
    QHash<QString, int> m_indexOf;
    QList<int> m_rowOf;
    QString m_base;
    QStringList m_paths;
    QString m_filter;
    QList<int> m_visible;
};
