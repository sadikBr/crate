#include "mpris.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QUrl>

#include "backend.h"

namespace {
const QString objectPath = QStringLiteral("/org/mpris/MediaPlayer2");

QString loopName(int repeat) {
    return repeat == Backend::RepeatOne ? "Track" : repeat == Backend::RepeatAll ? "Playlist" : "None";
}
} // namespace

Mpris::Mpris(Backend *backend, QObject *parent) : QObject(parent), m_backend(backend) {
    new MprisRoot(this);
    auto *player = new MprisPlayer(this);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    // A second window gets its own name, as the spec asks.
    m_service = QStringLiteral("org.mpris.MediaPlayer2.crate");
    if (!bus.registerService(m_service)) {
        m_service += QStringLiteral(".instance%1").arg(QCoreApplication::applicationPid());
        bus.registerService(m_service);
    }
    bus.registerObject(objectPath, this);

    connect(backend, &Backend::playingChanged, this, [this] { changed({{"PlaybackStatus", playbackStatus()}}); });
    connect(backend, &Backend::currentChanged, this, [this] {
        changed({{"Metadata", metadata()}, {"PlaybackStatus", playbackStatus()}});
    });
    connect(backend, &Backend::artChanged, this, [this] { changed({{"Metadata", metadata()}}); });
    connect(backend, &Backend::durationChanged, this, [this] { changed({{"Metadata", metadata()}}); });
    connect(backend, &Backend::volumeChanged, this, [this] {
        changed({{"Volume", m_backend->muted() ? 0.0 : m_backend->volume()}});
    });
    connect(backend, &Backend::shuffleChanged, this, [this] { changed({{"Shuffle", m_backend->shuffle()}}); });
    connect(backend, &Backend::speedChanged, this, [this] { changed({{"Rate", m_backend->speed()}}); });
    connect(backend, &Backend::repeatChanged, this, [this] { changed({{"LoopStatus", loopName(m_backend->repeat())}}); });
    connect(backend, &Backend::seeked, player, [player](qint64 ms) { emit player->Seeked(ms * 1000); });
}

Mpris::~Mpris() {
    if (!m_service.isEmpty())
        QDBusConnection::sessionBus().unregisterService(m_service);
}

QString Mpris::playbackStatus() const {
    if (m_backend->playing())
        return "Playing";
    return m_backend->currentPath().isEmpty() ? "Stopped" : "Paused";
}

QVariantMap Mpris::metadata() const {
    const QString path = m_backend->currentPath();
    if (path.isEmpty())
        return {{"mpris:trackid", QVariant::fromValue(QDBusObjectPath("/org/mpris/MediaPlayer2/TrackList/NoTrack"))}};
    QVariantMap data{
        {"mpris:trackid", QVariant::fromValue(QDBusObjectPath(
                              QStringLiteral("/dev/crate/track/%1").arg(qHash(path) & 0x7fffffff)))},
        {"xesam:title", m_backend->currentTitle()},
        {"xesam:url", QUrl::fromLocalFile(path).toString()},
    };
    if (m_backend->duration() > 0)
        data["mpris:length"] = qlonglong(m_backend->duration() * 1000);
    if (!m_backend->currentArtist().isEmpty())
        data["xesam:artist"] = QStringList{m_backend->currentArtist()};
    if (!m_backend->artUrl().isEmpty())
        data["mpris:artUrl"] = m_backend->artUrl();
    if (!m_backend->currentAlbum().isEmpty())
        data["xesam:album"] = m_backend->currentAlbum();
    return data;
}

void Mpris::changed(const QVariantMap &properties) {
    if (m_service.isEmpty())
        return;
    QDBusMessage signal = QDBusMessage::createSignal(objectPath, "org.freedesktop.DBus.Properties", "PropertiesChanged");
    signal << QStringLiteral("org.mpris.MediaPlayer2.Player") << properties << QStringList();
    QDBusConnection::sessionBus().send(signal);
}

void MprisRoot::Raise() {
    emit m_mpris->backend()->raiseRequested();
}

void MprisRoot::Quit() {
    QCoreApplication::quit();
}

QString MprisPlayer::loopStatus() const {
    return loopName(m_mpris->backend()->repeat());
}

void MprisPlayer::setLoopStatus(const QString &status) {
    m_mpris->backend()->setRepeat(status == "Track" ? Backend::RepeatOne
                                  : status == "Playlist" ? Backend::RepeatAll
                                                         : Backend::RepeatOff);
}

double MprisPlayer::rate() const {
    return m_mpris->backend()->speed();
}

void MprisPlayer::setRate(double rate) {
    // A rate of 0 is pausing, which Pause does.
    if (rate > 0)
        m_mpris->backend()->setSpeed(rate);
}

double MprisPlayer::minimumRate() const {
    return Backend::slowest;
}

double MprisPlayer::maximumRate() const {
    return Backend::fastest;
}

bool MprisPlayer::shuffle() const {
    return m_mpris->backend()->shuffle();
}

void MprisPlayer::setShuffle(bool shuffle) {
    m_mpris->backend()->setShuffle(shuffle);
}

double MprisPlayer::volume() const {
    return m_mpris->backend()->muted() ? 0.0 : m_mpris->backend()->volume();
}

void MprisPlayer::setVolume(double volume) {
    m_mpris->backend()->setVolume(volume);
}

qlonglong MprisPlayer::position() const {
    return m_mpris->backend()->position() * 1000;
}

void MprisPlayer::Next() { m_mpris->backend()->next(); }
void MprisPlayer::Previous() { m_mpris->backend()->previous(); }
void MprisPlayer::Pause() { m_mpris->backend()->pause(); }
void MprisPlayer::PlayPause() { m_mpris->backend()->togglePlay(); }
void MprisPlayer::Stop() { m_mpris->backend()->stop(); }
void MprisPlayer::Play() { m_mpris->backend()->play(); }

void MprisPlayer::Seek(qlonglong offset) {
    m_mpris->backend()->seekBy(offset / 1000);
}

void MprisPlayer::SetPosition(const QDBusObjectPath &, qlonglong position) {
    m_mpris->backend()->seek(position / 1000);
}
