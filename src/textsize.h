#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>

// Follows the desktop's text size, live: `omarchy display text size` sets
// the shell's [font] base-size in ~/.config/omarchy/shell.toml, over the
// current theme's own shell.toml, 12 px when neither says. The window scales
// its type and rows by scale, the size over 12.
class TextSize : public QObject {
    Q_OBJECT
    Q_PROPERTY(double size READ size NOTIFY changed)
    Q_PROPERTY(double scale READ scale NOTIFY changed)

public:
    // Tests pass their own files, the first that says winning.
    explicit TextSize(const QStringList &files = {}, QObject *parent = nullptr);

    double size() const { return m_size; }
    double scale() const { return m_size / 12.0; }

    // The base-size in a shell.toml's [font] table, or 0 when it has none.
    static double readBaseSize(const QString &path);

signals:
    void changed();

private:
    void reload();

    QStringList m_files;
    double m_size = 12.0;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};
