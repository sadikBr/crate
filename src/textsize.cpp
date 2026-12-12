#include "textsize.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>

TextSize::TextSize(const QStringList &files, QObject *parent)
    : QObject(parent),
      m_files(!files.isEmpty() ? files
                               : QStringList{QDir::homePath() + "/.config/omarchy/shell.toml",
                                             QDir::homePath() + "/.local/state/omarchy/current/theme/shell.toml"}) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &TextSize::reload);
    reload();
}

double TextSize::readBaseSize(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    static const QRegularExpression table(R"(^\s*\[([^\]]+)\]\s*(#.*)?$)");
    static const QRegularExpression entry(R"(^\s*base-size\s*=\s*([0-9]+(\.[0-9]+)?)\s*(#.*)?$)");
    bool inFont = false;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine());
        if (const auto match = table.match(line); match.hasMatch()) {
            inFont = match.captured(1).trimmed() == "font";
            continue;
        }
        if (!inFont)
            continue;
        if (const auto match = entry.match(line); match.hasMatch())
            return match.captured(1).toDouble();
    }
    return 0;
}

void TextSize::reload() {
    double size = 0;
    for (const QString &path : m_files)
        if ((size = readBaseSize(path)) > 0)
            break;
    // Kept within what still lays out.
    size = size > 0 ? std::clamp(size, 8.0, 32.0) : 12.0;

    // A file replaced, or a theme switched by swapping a symlink, drops its
    // watch: watch the files and their folders afresh each time. A folder
    // that doesn't exist yet is watched through the nearest one that does.
    if (!m_watcher.files().isEmpty())
        m_watcher.removePaths(m_watcher.files());
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    for (const QString &path : m_files) {
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);
        QString folder = QFileInfo(path).absolutePath();
        while (!QFileInfo::exists(folder) && folder != "/")
            folder = QFileInfo(folder).absolutePath();
        if (!m_watcher.directories().contains(folder))
            m_watcher.addPath(folder);
    }

    if (!qFuzzyCompare(size, m_size)) {
        m_size = size;
        emit changed();
    }
}
