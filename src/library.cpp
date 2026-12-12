#include "library.h"

#include "durations.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>

namespace {

struct Folder {
    QString name;
    QString path;
    QStringList files;
    std::vector<Folder> subfolders;
    int total = 0;
};

// Natural order, so "2 Song" comes before "10 Song", and case doesn't split
// the list in two.
QCollator naturalOrder() {
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    return collator;
}

Folder walk(const QFileInfo &info, QSet<QString> &visited, const QCollator &order, QStringList *folders) {
    Folder folder{info.fileName(), info.absoluteFilePath(), {}, {}, 0};
    // A symlink back up the tree would otherwise be walked forever.
    const QString canonical = info.canonicalFilePath();
    if (canonical.isEmpty() || visited.contains(canonical))
        return folder;
    visited.insert(canonical);
    if (folders)
        *folders << folder.path;

    const QFileInfoList entries = QDir(folder.path).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &entry : entries) {
        if (entry.isDir()) {
            Folder sub = walk(entry, visited, order, folders);
            if (sub.total > 0) {
                folder.total += sub.total;
                folder.subfolders.push_back(std::move(sub));
            }
        } else if (Library::isAudio(entry.fileName())) {
            folder.files << entry.absoluteFilePath();
        }
    }
    folder.total += folder.files.size();

    std::sort(folder.files.begin(), folder.files.end(), [&](const QString &a, const QString &b) {
        return order.compare(QFileInfo(a).fileName(), QFileInfo(b).fileName()) < 0;
    });
    std::sort(folder.subfolders.begin(), folder.subfolders.end(),
              [&](const Folder &a, const Folder &b) { return order.compare(a.name, b.name) < 0; });
    return folder;
}

void flatten(Folder &folder, int parent, int depth, LibraryTree &tree) {
    const int index = tree.size();
    tree.append({folder.name, folder.path, folder.files, {}, parent, depth, folder.total});
    if (parent >= 0)
        tree[parent].children << index;
    for (Folder &sub : folder.subfolders)
        flatten(sub, index, depth + 1, tree);
}

} // namespace

bool Library::isAudio(const QString &fileName) {
    static const QSet<QString> extensions{"mp3", "flac", "ogg", "oga", "opus", "m4a", "aac", "wav", "aif",
                                          "aiff", "wma", "ape", "wv", "mka", "alac", "mpc", "spx"};
    if (fileName.startsWith('.'))
        return false;
    return extensions.contains(QFileInfo(fileName).suffix().toLower());
}

namespace {
bool isImage(const QString &fileName) {
    static const QSet<QString> extensions{"jpg", "jpeg", "png", "webp", "bmp", "gif"};
    return !fileName.startsWith('.') && extensions.contains(QFileInfo(fileName).suffix().toLower());
}

// The preferred picture among a folder's images, by name.
QString preferredImage(const QDir &dir, bool anyImage) {
    static const QStringList preferred{"cover", "folder", "front", "album", "albumart", "albumartsmall", "artwork"};
    QStringList images;
    for (const QFileInfo &entry : dir.entryInfoList(QDir::Files, QDir::Name | QDir::IgnoreCase))
        if (isImage(entry.fileName()))
            images << entry.absoluteFilePath();
    for (const QString &name : preferred)
        for (const QString &image : images)
            if (QFileInfo(image).completeBaseName().compare(name, Qt::CaseInsensitive) == 0)
                return image;
    // Anything that starts like one: "cover (front).jpg", "Folder-large.png".
    for (const QString &name : preferred)
        for (const QString &image : images)
            if (QFileInfo(image).completeBaseName().startsWith(name, Qt::CaseInsensitive))
                return image;
    return anyImage && !images.isEmpty() ? images.first() : QString();
}
} // namespace

QString Library::folderArt(const QString &folder) {
    const QDir dir(folder);
    if (const QString art = preferredImage(dir, false); !art.isEmpty())
        return art;
    static const QStringList artFolders{"artwork", "scans", "covers", "cover", "art", "images"};
    for (const QFileInfo &sub : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (artFolders.contains(sub.fileName().toLower()))
            if (const QString art = preferredImage(QDir(sub.absoluteFilePath()), true); !art.isEmpty())
                return art;
    return preferredImage(dir, true);
}

QString Library::trackArt(const QString &track, const QString &libraryRoot) {
    const QString folder = QFileInfo(track).absolutePath();
    if (const QString art = folderArt(folder); !art.isEmpty())
        return art;
    // Only a disc of an album ("Disc 2", "CD1") borrows its parent's
    // picture; an album without one doesn't take its artist's.
    static const QRegularExpression disc("^(disc|disk|cd|side)\\s*[-_.]?\\s*\\w{1,3}\\b",
                                         QRegularExpression::CaseInsensitiveOption);
    const QString parent = QFileInfo(folder).absolutePath();
    const QString root = QDir::cleanPath(libraryRoot);
    if (!root.isEmpty() && folder != root && (parent == root || parent.startsWith(root + '/'))
        && disc.match(QFileInfo(folder).fileName()).hasMatch())
        return folderArt(parent);
    return {};
}

QString Library::libraryArt(const LibraryTree &tree, int node) {
    if (node < 0 || node >= tree.size())
        return {};
    // Breadth first, so an artist shows their first album's cover rather
    // than one from deep inside a bonus folder.
    QList<int> queue{node};
    for (int looked = 0; !queue.isEmpty() && looked < 40; ++looked) {
        const int next = queue.takeFirst();
        if (const QString art = folderArt(tree[next].path); !art.isEmpty())
            return art;
        queue << tree[next].children;
    }
    return {};
}

LibraryTree Library::scan(const QString &root, QStringList *folders) {
    const QFileInfo info(root);
    if (!info.isDir() || !info.isReadable())
        return {};
    QSet<QString> visited;
    Folder folder = walk(info, visited, naturalOrder(), folders);
    // The root keeps the name the user knows it by, even when it is "/".
    if (folder.name.isEmpty())
        folder.name = info.absoluteFilePath();
    LibraryTree tree;
    flatten(folder, -1, 0, tree);
    return tree;
}

QStringList Library::tracks(const LibraryTree &tree, int node) {
    if (node < 0 || node >= tree.size())
        return {};
    QStringList found = tree[node].files;
    for (const int child : tree[node].children)
        found << tracks(tree, child);
    return found;
}

// LibraryModel

int LibraryModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant LibraryModel::data(const QModelIndex &index, int role) const {
    const int node = nodeAt(index.row());
    if (node < 0)
        return {};
    const LibraryNode &n = m_tree[node];
    switch (role) {
    case NameRole:
        return n.name;
    case DepthRole:
        return n.depth;
    case CountRole:
        return n.total;
    case HasChildrenRole:
        return !n.children.isEmpty();
    case ExpandedRole:
        return bool(m_expanded[node]);
    case PathRole:
        return n.path;
    }
    return {};
}

QHash<int, QByteArray> LibraryModel::roleNames() const {
    return {{NameRole, "name"},           {DepthRole, "depth"},       {CountRole, "trackCount"},
            {HasChildrenRole, "hasChildren"}, {ExpandedRole, "expanded"}, {PathRole, "path"}};
}

void LibraryModel::setTree(const LibraryTree &tree, const QSet<QString> &expanded) {
    beginResetModel();
    m_tree = tree;
    m_expanded = QList<bool>(tree.size(), false);
    for (int i = 0; i < tree.size(); ++i)
        m_expanded[i] = i == 0 || expanded.contains(tree[i].path);
    m_rows.clear();
    if (!tree.isEmpty())
        m_rows = QList<int>{0} + visibleBelow(0);
    endResetModel();
    emit countChanged();
}

QSet<QString> LibraryModel::expandedPaths() const {
    QSet<QString> paths;
    for (int i = 0; i < m_tree.size(); ++i)
        if (m_expanded[i])
            paths << m_tree[i].path;
    return paths;
}

QList<int> LibraryModel::visibleBelow(int node) const {
    QList<int> rows;
    if (!m_expanded[node])
        return rows;
    for (const int child : m_tree[node].children)
        rows << child << visibleBelow(child);
    return rows;
}

int LibraryModel::visibleRowOf(int node) const {
    while (node >= 0) {
        if (const int row = rowOf(node); row >= 0)
            return row;
        node = m_tree[node].parent;
    }
    return m_rows.isEmpty() ? -1 : 0;
}

int LibraryModel::rowOfPath(const QString &path) const {
    for (int i = 0; i < m_tree.size(); ++i)
        if (m_tree[i].path == path)
            return visibleRowOf(i);
    return -1;
}

int LibraryModel::parentRow(int row) const {
    const int node = nodeAt(row);
    return node >= 0 ? rowOf(m_tree[node].parent) : -1;
}

bool LibraryModel::isExpanded(int row) const {
    const int node = nodeAt(row);
    return node >= 0 && m_expanded[node];
}

bool LibraryModel::hasChildrenAt(int row) const {
    const int node = nodeAt(row);
    return node >= 0 && !m_tree[node].children.isEmpty();
}

bool LibraryModel::expand(int row) {
    const int node = nodeAt(row);
    if (node < 0 || m_expanded[node] || m_tree[node].children.isEmpty())
        return false;
    m_expanded[node] = true;
    const QList<int> added = visibleBelow(node);
    beginInsertRows({}, row + 1, row + int(added.size()));
    for (int i = 0; i < added.size(); ++i)
        m_rows.insert(row + 1 + i, added[i]);
    endInsertRows();
    emit dataChanged(index(row), index(row), {ExpandedRole});
    emit countChanged();
    return true;
}

bool LibraryModel::collapse(int row) {
    const int node = nodeAt(row);
    if (node < 0 || !m_expanded[node] || m_tree[node].children.isEmpty())
        return false;
    const int removed = int(visibleBelow(node).size());
    beginRemoveRows({}, row + 1, row + removed);
    m_rows.remove(row + 1, removed);
    m_expanded[node] = false;
    endRemoveRows();
    emit dataChanged(index(row), index(row), {ExpandedRole});
    emit countChanged();
    return true;
}

// TrackModel

int TrackModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : int(m_visible.size());
}

QString TrackModel::titleOf(const QString &path) {
    return QFileInfo(path).completeBaseName();
}

QVariant TrackModel::data(const QModelIndex &index, int role) const {
    if (index.row() < 0 || index.row() >= m_visible.size())
        return {};
    const QString &path = m_paths[m_visible[index.row()]];
    switch (role) {
    case TitleRole:
        return titleOf(path);
    case FolderRole: {
        // Where in the library the track lives, empty when it's directly in it.
        const QString folder = QDir(m_base).relativeFilePath(QFileInfo(path).absolutePath());
        return folder == "." ? QString() : folder;
    }
    case PathRole:
        return path;
    case NumberRole:
        return index.row() + 1;
    case DurationRole:
        return m_durations ? m_durations->duration(path) : qint64(-1);
    }
    return {};
}

QHash<int, QByteArray> TrackModel::roleNames() const {
    return {{TitleRole, "title"}, {FolderRole, "folder"}, {PathRole, "path"}, {NumberRole, "number"},
            {DurationRole, "duration"}};
}

void TrackModel::setDurations(Durations *durations) {
    m_durations = durations;
    connect(durations, &Durations::known, this, &TrackModel::durationKnown);
}

void TrackModel::durationKnown(const QString &path) {
    const auto it = m_indexOf.constFind(path);
    if (it == m_indexOf.constEnd())
        return;
    const int row = m_rowOf.value(*it, -1);
    if (row >= 0)
        emit dataChanged(index(row), index(row), {DurationRole});
}

qint64 TrackModel::totalDuration() const {
    if (!m_durations || m_paths.isEmpty())
        return -1;
    qint64 total = 0;
    for (const QString &path : m_paths) {
        const qint64 length = m_durations->duration(path);
        if (length < 0)
            return -1;
        total += length;
    }
    return total;
}

void TrackModel::setTracks(const QString &base, const QStringList &paths) {
    beginResetModel();
    m_base = base;
    m_paths = paths;
    m_indexOf.clear();
    for (int i = 0; i < paths.size(); ++i)
        m_indexOf.insert(paths[i], i);
    refilter();
    endResetModel();
    emit countChanged();
}

void TrackModel::setFilter(const QString &filter) {
    if (filter == m_filter)
        return;
    beginResetModel();
    m_filter = filter;
    refilter();
    endResetModel();
    emit countChanged();
}

void TrackModel::refilter() {
    m_visible.clear();
    const QStringList words = m_filter.split(' ', Qt::SkipEmptyParts);
    for (int i = 0; i < m_paths.size(); ++i) {
        // Every word matches somewhere in the path below the library, so
        // "beatles help" finds Help! in the Beatles folder.
        const QString where = QDir(m_base).relativeFilePath(m_paths[i]);
        if (std::all_of(words.begin(), words.end(),
                        [&](const QString &w) { return where.contains(w, Qt::CaseInsensitive); }))
            m_visible << i;
    }
    // Where each track shows, so a length that arrives finds its row at once.
    m_rowOf = QList<int>(m_paths.size(), -1);
    for (int row = 0; row < m_visible.size(); ++row)
        m_rowOf[m_visible[row]] = row;
}

QString TrackModel::pathAt(int row) const {
    return row >= 0 && row < m_visible.size() ? m_paths[m_visible[row]] : QString();
}

int TrackModel::rowOfPath(const QString &path) const {
    for (int i = 0; i < m_visible.size(); ++i)
        if (m_paths[m_visible[i]] == path)
            return i;
    return -1;
}

QStringList TrackModel::visiblePaths() const {
    QStringList paths;
    for (const int i : m_visible)
        paths << m_paths[i];
    return paths;
}
