#include "trackinfo.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>

namespace {
// Enough to keep the disk busy without crowding the machine.
constexpr int parallel = 4;
// The first line of the cache, so a cache from another version is ignored.
const QByteArray cacheHeader = "crate-tracks\t1\n";

// "-6.54 dB" to -6.54.
double decibels(const QString &value) {
    bool ok = false;
    const double db = value.section(' ', 0, 0).trimmed().toDouble(&ok);
    return ok && std::isfinite(db) ? db : std::nan("");
}

// "3/12" to 3.
int ordinal(const QString &value) {
    return value.section('/', 0, 0).trimmed().toInt();
}

// Tabs and line breaks would break the cache's lines.
QString oneLine(QString text) {
    return text.replace('\t', ' ').replace('\n', ' ').replace('\r', ' ').trimmed();
}

QString number(double value) {
    return std::isnan(value) ? QString() : QString::number(value, 'f', 2);
}
} // namespace

TrackTags TrackTags::fromProbe(const QByteArray &json) {
    TrackTags tags;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const QJsonObject format = root.value("format").toObject();
    bool ok = false;
    const double seconds = format.value("duration").toString().toDouble(&ok);
    if (ok && seconds > 0 && std::isfinite(seconds))
        tags.duration = qint64(std::llround(seconds * 1000));

    // Tag names differ in case from format to format.
    QHash<QString, QString> values;
    auto take = [&](const QJsonObject &object) {
        for (auto it = object.begin(); it != object.end(); ++it)
            if (!values.contains(it.key().toLower()))
                values.insert(it.key().toLower(), it.value().toString());
    };
    take(format.value("tags").toObject());
    take(root.value("streams").toArray().first().toObject().value("tags").toObject());

    tags.title = values.value("title").trimmed();
    tags.artist = values.value("artist").trimmed();
    if (tags.artist.isEmpty())
        tags.artist = values.value("album_artist").trimmed();
    tags.album = values.value("album").trimmed();
    tags.track = ordinal(values.value("track", values.value("tracknumber")));
    tags.disc = ordinal(values.value("disc", values.value("discnumber")));
    tags.trackGain = decibels(values.value("replaygain_track_gain"));
    tags.albumGain = decibels(values.value("replaygain_album_gain"));
    // Opus keeps its gain as R128, in 1/256 dB against -23 LUFS, where
    // ReplayGain aims for -18: 5 dB louder.
    auto r128 = [&](const QString &key) {
        bool ok = false;
        const int value = values.value(key).toInt(&ok);
        return ok ? value / 256.0 + 5.0 : std::nan("");
    };
    if (std::isnan(tags.trackGain))
        tags.trackGain = r128("r128_track_gain");
    if (std::isnan(tags.albumGain))
        tags.albumGain = r128("r128_album_gain");
    return tags;
}

TrackInfo::TrackInfo(const QString &ffprobe, const QString &cacheFile, QObject *parent)
    : QObject(parent), m_ffprobe(ffprobe.isEmpty() ? QStringLiteral("ffprobe") : ffprobe), m_cacheFile(cacheFile) {
    // Results come in bursts; write once they pause.
    m_saveSoon.setSingleShot(true);
    m_saveSoon.setInterval(2000);
    connect(&m_saveSoon, &QTimer::timeout, this, &TrackInfo::save);
    load();
}

TrackInfo::~TrackInfo() {
    m_waiting.clear();
    for (QProcess *process : m_running.keys()) {
        process->disconnect(this);
        process->kill();
        process->waitForFinished(500);
        delete process;
    }
    save();
}

TrackTags TrackInfo::tags(const QString &path) const {
    const auto it = m_entries.constFind(path);
    return it == m_entries.constEnd() ? TrackTags() : it->tags;
}

qint64 TrackInfo::duration(const QString &path) const {
    const auto it = m_entries.constFind(path);
    return it == m_entries.constEnd() ? -1 : it->tags.duration;
}

void TrackInfo::request(const QStringList &paths) {
    m_waiting.clear();
    QSet<QString> running;
    for (const QString &path : m_running)
        running.insert(path);
    for (const QString &path : paths) {
        if (m_failed.contains(path) || running.contains(path))
            continue;
        if (!m_checked.contains(path)) {
            m_checked.insert(path);
            const QFileInfo info(path);
            const auto it = m_entries.constFind(path);
            if (it != m_entries.constEnd() && it->size == info.size()
                && it->modified == info.lastModified().toMSecsSinceEpoch()) {
                if (it->probed)
                    continue;
            } else {
                // Changed since it was read, or never was.
                m_entries.remove(path);
            }
        } else if (isKnown(path)) {
            continue;
        }
        m_waiting << path;
    }
    startMore();
}

void TrackInfo::learn(const QString &path, qint64 milliseconds) {
    if (milliseconds <= 0 || isKnown(path) || duration(path) == milliseconds)
        return;
    TrackTags tags = this->tags(path);
    tags.duration = milliseconds;
    store(path, tags, false);
}

void TrackInfo::startMore() {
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
        process->start(m_ffprobe, {"-v", "error", "-select_streams", "a:0", "-show_entries",
                                   "format=duration:format_tags:stream_tags", "-of", "json", "--", path});
    }
}

void TrackInfo::finished(QProcess *process, const QString &path) {
    if (!m_running.contains(process))
        return;
    m_running.remove(process);
    const TrackTags tags = TrackTags::fromProbe(process->readAllStandardOutput());
    process->deleteLater();
    if (tags.duration > 0)
        store(path, tags, true);
    else
        m_failed.insert(path);
    startMore();
}

void TrackInfo::store(const QString &path, const TrackTags &tags, bool probed) {
    const QFileInfo info(path);
    m_entries.insert(path, {info.size(), info.lastModified().toMSecsSinceEpoch(), probed, tags});
    m_dirty = true;
    m_saveSoon.start();
    emit known(path);
}

// After the header, one line a track: size, modification time, whether
// ffprobe read it, length, track, disc, the two gains, title, artist, album,
// and the path last, separated by tabs.
void TrackInfo::load() {
    QFile file(m_cacheFile);
    if (!file.open(QIODevice::ReadOnly) || file.readLine() != cacheHeader)
        return;
    while (!file.atEnd()) {
        QByteArray line = file.readLine();
        if (line.endsWith('\n'))
            line.chop(1);
        const QStringList parts = QString::fromUtf8(line).split('\t');
        if (parts.size() < 12)
            continue;
        Entry entry;
        entry.size = parts[0].toLongLong();
        entry.modified = parts[1].toLongLong();
        entry.probed = parts[2] == "1";
        entry.tags.duration = parts[3].toLongLong();
        entry.tags.track = parts[4].toInt();
        entry.tags.disc = parts[5].toInt();
        entry.tags.trackGain = parts[6].isEmpty() ? std::nan("") : parts[6].toDouble();
        entry.tags.albumGain = parts[7].isEmpty() ? std::nan("") : parts[7].toDouble();
        entry.tags.title = parts[8];
        entry.tags.artist = parts[9];
        entry.tags.album = parts[10];
        m_entries.insert(parts.mid(11).join('\t'), entry);
    }
}

void TrackInfo::save() {
    if (!m_dirty || m_cacheFile.isEmpty())
        return;
    QDir().mkpath(QFileInfo(m_cacheFile).absolutePath());
    QSaveFile file(m_cacheFile);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(cacheHeader);
    for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) {
        const TrackTags &t = it->tags;
        if (t.duration <= 0 || it.key().contains('\n'))
            continue;
        const QStringList fields{QString::number(it->size), QString::number(it->modified), it->probed ? "1" : "0",
                                 QString::number(t.duration), QString::number(t.track), QString::number(t.disc),
                                 number(t.trackGain), number(t.albumGain), oneLine(t.title), oneLine(t.artist),
                                 oneLine(t.album), it.key()};
        file.write(fields.join('\t').toUtf8() + '\n');
    }
    if (file.commit())
        m_dirty = false;
}
