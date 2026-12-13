#include "library.h"

#include <QUrl>

#include "trackinfo.h"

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

Folder walk(const QFileInfo &info, QSet<QString> &visited, QStringList *folders) {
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
            Folder sub = walk(entry, visited, folders);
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
        return Library::naturalCompare(QFileInfo(a).fileName(), QFileInfo(b).fileName()) < 0;
    });
    std::sort(folder.subfolders.begin(), folder.subfolders.end(),
              [&](const Folder &a, const Folder &b) { return Library::naturalCompare(a.name, b.name) < 0; });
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

int Library::naturalCompare(const QString &a, const QString &b) {
    thread_local const QCollator text = [] {
        QCollator collator;
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        return collator;
    }();
    // The end of the run of digits, or of other characters, from i.
    const auto run = [](const QString &s, qsizetype i) {
        const bool digits = s[i].isDigit();
        while (i < s.size() && s[i].isDigit() == digits)
            ++i;
        return i;
    };
    qsizetype i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        const qsizetype endA = run(a, i), endB = run(b, j);
        int order = 0;
        if (a[i].isDigit() != b[j].isDigit()) {
            // A number comes before words, in whichever script.
            order = a[i].isDigit() ? -1 : 1;
        } else if (a[i].isDigit()) {
            // As numbers, in any script's digits: leading zeros aside, the
            // longer is the larger, then digit by digit.
            while (i < endA - 1 && a[i].digitValue() == 0)
                ++i;
            while (j < endB - 1 && b[j].digitValue() == 0)
                ++j;
            if (endA - i != endB - j)
                order = endA - i < endB - j ? -1 : 1;
            for (qsizetype k = 0; order == 0 && k < endA - i; ++k)
                order = a[i + k].digitValue() - b[j + k].digitValue();
        } else {
            order = text.compare(QStringView(a).sliced(i, endA - i), QStringView(b).sliced(j, endB - j));
        }
        if (order != 0)
            return order < 0 ? -1 : 1;
        i = endA;
        j = endB;
    }
    if (i < a.size() || j < b.size())
        return i < a.size() ? 1 : -1;
    // The same but for case or leading zeros: still one order, every time.
    const int whole = text.compare(a, b);
    return whole != 0 ? whole : QString::compare(a, b);
}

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

QString Library::firstTrack(const LibraryTree &tree, int node) {
    if (node < 0 || node >= tree.size())
        return {};
    QList<int> queue{node};
    while (!queue.isEmpty()) {
        const int next = queue.takeFirst();
        if (!tree[next].files.isEmpty())
            return tree[next].files.first();
        queue << tree[next].children;
    }
    return {};
}

QString Library::libraryArt(const LibraryTree &tree, int node,
                            const std::function<QString(const QString &track)> &embedded) {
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
    return embedded ? embedded(firstTrack(tree, node)) : QString();
}

LibraryTree Library::scan(const QString &root, QStringList *folders) {
    const QFileInfo info(root);
    if (!info.isDir() || !info.isReadable())
        return {};
    QSet<QString> visited;
    Folder folder = walk(info, visited, folders);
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
    case ArtRole: {
        auto it = m_art.constFind(node);
        if (it == m_art.cend()) {
            const QString art = Library::libraryArt(m_tree, node, m_embedded);
            it = m_art.insert(node, art.isEmpty() ? QString() : QUrl::fromLocalFile(art).toString());
        }
        return *it;
    }
    }
    return {};
}

QHash<int, QByteArray> LibraryModel::roleNames() const {
    return {{NameRole, "name"},           {DepthRole, "depth"},       {CountRole, "trackCount"},
            {HasChildrenRole, "hasChildren"}, {ExpandedRole, "expanded"}, {PathRole, "path"},
            {ArtRole, "art"}};
}

void LibraryModel::refreshArt() {
    bool changed = false;
    for (auto it = m_art.begin(); it != m_art.end();) {
        if (it->isEmpty()) {
            it = m_art.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    if (changed && !m_rows.isEmpty())
        emit dataChanged(index(0), index(int(m_rows.size()) - 1), {ArtRole});
}

void LibraryModel::setTree(const LibraryTree &tree, const QSet<QString> &expanded) {
    beginResetModel();
    m_tree = tree;
    m_art.clear();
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

int LibraryModel::reveal(int node) {
    if (node < 0 || node >= m_tree.size())
        return -1;
    QList<int> above;
    for (int parent = m_tree[node].parent; parent >= 0; parent = m_tree[parent].parent)
        above.prepend(parent);
    for (const int parent : above)
        expand(rowOf(parent));
    return rowOf(node);
}

int LibraryModel::nodeOfFolder(const QString &folder) const {
    int best = -1;
    for (int i = 0; i < m_tree.size(); ++i) {
        const QString &path = m_tree[i].path;
        if ((folder == path || folder.startsWith(path + '/'))
            && (best < 0 || path.size() > m_tree[best].path.size()))
            best = i;
    }
    return best;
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

QString TrackModel::folderOf(const QString &path) const {
    // Where in the library the track lives, empty when it's directly in it.
    const QString folder = QDir(m_base).relativeFilePath(QFileInfo(path).absolutePath());
    return folder == "." ? QString() : folder;
}

QVariant TrackModel::data(const QModelIndex &index, int role) const {
    if (index.row() < 0 || index.row() >= m_visible.size())
        return {};
    const QString &path = m_paths[m_visible[index.row()]];
    const TrackTags tags = m_info ? m_info->tags(path) : TrackTags();
    switch (role) {
    case TitleRole:
        return tags.title.isEmpty() ? titleOf(path) : tags.title;
    case SubtitleRole: {
        QStringList parts;
        if (!tags.artist.isEmpty())
            parts << tags.artist;
        if (const QString folder = folderOf(path); !folder.isEmpty())
            parts << folder;
        return parts.join(QStringLiteral("  ·  "));
    }
    case FolderRole:
        return folderOf(path);
    case PathRole:
        return path;
    case NumberRole:
        return index.row() + 1;
    case DurationRole:
        return tags.duration;
    case ArtistRole:
        return tags.artist;
    case AlbumRole:
        return tags.album;
    }
    return {};
}

QHash<int, QByteArray> TrackModel::roleNames() const {
    return {{TitleRole, "title"},   {SubtitleRole, "subtitle"}, {FolderRole, "folder"}, {PathRole, "path"},
            {NumberRole, "number"}, {DurationRole, "duration"}, {ArtistRole, "artist"}, {AlbumRole, "album"}};
}

void TrackModel::setInfo(TrackInfo *info) {
    m_info = info;
    connect(info, &TrackInfo::known, this, &TrackModel::infoKnown);
}

void TrackModel::infoKnown(const QString &path) {
    const auto it = m_indexOf.constFind(path);
    if (it == m_indexOf.constEnd())
        return;
    const int row = m_rowOf.value(*it, -1);
    if (row >= 0)
        emit dataChanged(index(row), index(row), {TitleRole, SubtitleRole, DurationRole, ArtistRole, AlbumRole});
}

qint64 TrackModel::totalDuration() const {
    if (!m_info || m_paths.isEmpty())
        return -1;
    qint64 total = 0;
    for (const QString &path : m_paths) {
        const qint64 length = m_info->duration(path);
        if (length < 0)
            return -1;
        total += length;
    }
    return total;
}

QStringList TrackModel::inAlbumOrder(const QStringList &paths, const TrackInfo *info) {
    if (!info)
        return paths;
    QStringList ordered;
    // The tracks come grouped by folder; sort each group on its own.
    for (int start = 0; start < paths.size();) {
        const QString folder = QFileInfo(paths[start]).absolutePath();
        int end = start;
        while (end < paths.size() && QFileInfo(paths[end]).absolutePath() == folder)
            ++end;
        QStringList group = paths.mid(start, end - start);
        const bool numbered = std::all_of(group.begin(), group.end(), [&](const QString &path) {
            return info->isKnown(path) && info->tags(path).track > 0;
        });
        if (numbered)
            std::stable_sort(group.begin(), group.end(), [&](const QString &a, const QString &b) {
                const TrackTags x = info->tags(a), y = info->tags(b);
                return std::pair(x.disc, x.track) < std::pair(y.disc, y.track);
            });
        ordered << group;
        start = end;
    }
    return ordered;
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
        if (words.isEmpty()) {
            m_visible << i;
            continue;
        }
        // Every word matches somewhere in the path below the library or the
        // tags, so "beatles help" finds Help! in the Beatles folder.
        QString where = QDir(m_base).relativeFilePath(m_paths[i]);
        if (m_info) {
            const TrackTags tags = m_info->tags(m_paths[i]);
            where += ' ' + tags.title + ' ' + tags.artist + ' ' + tags.album;
        }
        if (std::all_of(words.begin(), words.end(),
                        [&](const QString &w) { return where.contains(w, Qt::CaseInsensitive); }))
            m_visible << i;
    }
    // Where each track shows, so tags that arrive find their row at once.
    m_rowOf = QList<int>(m_paths.size(), -1);
    for (int row = 0; row < m_visible.size(); ++row)
        m_rowOf[m_visible[row]] = row;
}

QString TrackModel::pathAt(int row) const {
    return row >= 0 && row < m_visible.size() ? m_paths[m_visible[row]] : QString();
}

int TrackModel::rowOfPath(const QString &path) const {
    const auto it = m_indexOf.constFind(path);
    return it == m_indexOf.constEnd() ? -1 : m_rowOf.value(*it, -1);
}

QStringList TrackModel::visiblePaths() const {
    QStringList paths;
    for (const int i : m_visible)
        paths << m_paths[i];
    return paths;
}
