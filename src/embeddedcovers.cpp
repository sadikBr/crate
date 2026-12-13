#include "embeddedcovers.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>

namespace {
constexpr int parallel = 2;
// Big enough for a card at twice the pixels, small enough to load fast.
constexpr int longestSide = 600;
} // namespace

EmbeddedCovers::EmbeddedCovers(const QString &ffmpeg, const QString &directory, QObject *parent)
    : QObject(parent), m_ffmpeg(ffmpeg.isEmpty() ? QStringLiteral("ffmpeg") : ffmpeg), m_directory(directory) {}

EmbeddedCovers::~EmbeddedCovers() {
    m_waiting.clear();
    for (auto it = m_running.cbegin(); it != m_running.cend(); ++it) {
        QProcess *process = it.key();
        process->disconnect(this);
        process->kill();
        process->waitForFinished(500);
        // Half a picture isn't kept.
        QFile::remove(fileFor(it.value()) + ".part.jpg");
        delete process;
    }
}

QString EmbeddedCovers::fileFor(const QString &track) const {
    const QFileInfo info(track);
    const QByteArray key = track.toUtf8() + '\n' + QByteArray::number(info.size()) + '\n'
                           + QByteArray::number(info.lastModified().toMSecsSinceEpoch());
    return m_directory + '/'
           + QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex());
}

EmbeddedCovers::State EmbeddedCovers::state(const QString &file) const {
    if (QFileInfo(file + ".jpg").size() > 0)
        return State::Taken;
    if (QFile::exists(file + ".none"))
        return State::None;
    return State::Unknown;
}

QString EmbeddedCovers::cover(const QString &track) {
    if (track.isEmpty())
        return {};
    const QString file = fileFor(track);
    switch (state(file)) {
    case State::Taken:
        return file + ".jpg";
    case State::None:
        return {};
    case State::Unknown:
        break;
    }
    if (!m_missing && !m_asked.contains(track)) {
        m_asked.insert(track);
        m_waiting << track;
        startMore();
    }
    return {};
}

void EmbeddedCovers::startMore() {
    while (!m_missing && m_running.size() < parallel && !m_waiting.isEmpty()) {
        const QString track = m_waiting.takeFirst();
        if (!QDir().mkpath(m_directory)) {
            m_waiting.clear();
            return;
        }
        auto *process = new QProcess(this);
        m_running.insert(process, track);
        connect(process, &QProcess::finished, this, [this, process] { finished(process); });
        connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart)
                return;
            // Without ffmpeg folders keep the picture they had: none.
            m_missing = true;
            m_waiting.clear();
            finished(process);
        });
        const QString scale = QStringLiteral("scale='min(%1,iw)':'min(%1,ih)':force_original_aspect_ratio=decrease")
                                  .arg(longestSide);
        process->start(m_ffmpeg, {"-v", "error", "-nostdin", "-y", "-i", track, "-an", "-map", "0:v:0",
                                  "-frames:v", "1", "-vf", scale, "-q:v", "3", "-f", "mjpeg",
                                  fileFor(track) + ".part.jpg"});
    }
}

void EmbeddedCovers::finished(QProcess *process) {
    if (!m_running.contains(process))
        return;
    const QString track = m_running.take(process);
    process->deleteLater();
    const QString file = fileFor(track);
    const QString part = file + ".part.jpg";
    bool taken = !m_missing && process->exitStatus() == QProcess::NormalExit && process->exitCode() == 0
                       && QFileInfo(part).size() > 0;
    if (taken) {
        QFile::remove(file + ".jpg");
        taken = QFile::rename(part, file + ".jpg");
    }
    QFile::remove(part);
    if (taken) {
        emit found(track);
    } else if (!m_missing) {
        // Nothing embedded: remembered, so the next launch doesn't ask.
        QFile marker(file + ".none");
        marker.open(QIODevice::WriteOnly);
    }
    startMore();
}
