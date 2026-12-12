#include "durations.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>

#include <cmath>

namespace {
// Enough to keep the disk busy without crowding the machine.
constexpr int parallel = 4;
} // namespace

Durations::Durations(const QString &ffprobe, const QString &cacheFile, QObject *parent)
    : QObject(parent), m_ffprobe(ffprobe.isEmpty() ? QStringLiteral("ffprobe") : ffprobe), m_cacheFile(cacheFile) {
    // Results come in bursts; write once they pause.
    m_saveSoon.setSingleShot(true);
    m_saveSoon.setInterval(2000);
    connect(&m_saveSoon, &QTimer::timeout, this, &Durations::save);
    load();
}

Durations::~Durations() {
    m_waiting.clear();
    for (QProcess *process : m_running.keys()) {
        process->disconnect(this);
        process->kill();
        process->waitForFinished(500);
        delete process;
    }
    save();
}

qint64 Durations::duration(const QString &path) const {
    const auto it = m_entries.constFind(path);
    return it == m_entries.constEnd() ? -1 : it->milliseconds;
}

void Durations::request(const QStringList &paths) {
    m_waiting.clear();
    for (const QString &path : paths) {
        if (m_failed.contains(path))
            continue;
        if (!m_checked.contains(path)) {
            m_checked.insert(path);
            const QFileInfo info(path);
            const auto it = m_entries.constFind(path);
            if (it != m_entries.constEnd() && it->size == info.size()
                && it->modified == info.lastModified().toMSecsSinceEpoch())
                continue;
            // Changed since it was measured, or never was.
            m_entries.remove(path);
        } else if (m_entries.contains(path)) {
            continue;
        }
        if (!m_running.values().contains(path))
            m_waiting << path;
    }
    startMore();
}

void Durations::learn(const QString &path, qint64 milliseconds) {
    if (milliseconds <= 0 || duration(path) == milliseconds)
        return;
    m_checked.insert(path);
    m_waiting.removeAll(path);
    store(path, milliseconds);
}

void Durations::startMore() {
    while (!m_missing && m_running.size() < parallel && !m_waiting.isEmpty()) {
        const QString path = m_waiting.takeFirst();
        auto *process = new QProcess(this);
        m_running.insert(process, path);
        connect(process, &QProcess::finished, this, [this, process, path] { finished(process, path); });
        connect(process, &QProcess::errorOccurred, this, [this, process, path](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart)
                return;
            m_missing = true;
            m_waiting.clear();
            emit missingTool();
            finished(process, path);
        });
        process->start(m_ffprobe, {"-v", "error", "-show_entries", "format=duration", "-of",
                                   "default=noprint_wrappers=1:nokey=1", "--", path});
    }
}

void Durations::finished(QProcess *process, const QString &path) {
    if (!m_running.contains(process))
        return;
    m_running.remove(process);
    bool ok = false;
    const double seconds = QString::fromUtf8(process->readAllStandardOutput()).trimmed().toDouble(&ok);
    process->deleteLater();
    if (ok && seconds > 0 && std::isfinite(seconds))
        store(path, qint64(std::llround(seconds * 1000)));
    else
        m_failed.insert(path);
    startMore();
}

void Durations::store(const QString &path, qint64 milliseconds) {
    const QFileInfo info(path);
    m_entries.insert(path, {info.size(), info.lastModified().toMSecsSinceEpoch(), milliseconds});
    m_dirty = true;
    m_saveSoon.start();
    emit known(path);
}

// The cache is one line a track: length, size, modification time, path,
// separated by tabs, the path last since it may hold anything but a newline.
void Durations::load() {
    QFile file(m_cacheFile);
    if (!file.open(QIODevice::ReadOnly))
        return;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).chopped(1);
        const QStringList parts = line.split('\t');
        if (parts.size() < 4)
            continue;
        const QString path = parts.mid(3).join('\t');
        m_entries.insert(path, {parts[1].toLongLong(), parts[2].toLongLong(), parts[0].toLongLong()});
    }
}

void Durations::save() {
    if (!m_dirty || m_cacheFile.isEmpty())
        return;
    QDir().mkpath(QFileInfo(m_cacheFile).absolutePath());
    QSaveFile file(m_cacheFile);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return;
    for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) {
        if (it->milliseconds <= 0 || it.key().contains('\n'))
            continue;
        file.write(QStringLiteral("%1\t%2\t%3\t%4\n")
                       .arg(it->milliseconds)
                       .arg(it->size)
                       .arg(it->modified)
                       .arg(it.key())
                       .toUtf8());
    }
    if (file.commit())
        m_dirty = false;
}
