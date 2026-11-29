#include "platform/linux/MprisService.h"

#include <QCoreApplication>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QLoggingCategory>
#include <QVariantMap>

#include <algorithm>

Q_LOGGING_CATEGORY(lcMpris, "pulse.mpris")

namespace pulse::platform {

namespace {

const QString kBusPrefix = QStringLiteral("org.mpris.MediaPlayer2.");
const QString kObjectPath = QStringLiteral("/org/mpris/MediaPlayer2");
const QString kRootInterface = QStringLiteral("org.mpris.MediaPlayer2");
const QString kPlayerInterface = QStringLiteral("org.mpris.MediaPlayer2.Player");
const QString kNoTrack = QStringLiteral("/org/mpris/MediaPlayer2/TrackList/NoTrack");
const QString kTrackPrefix = QStringLiteral("/org/pulse/Track/");

QString playbackName(MediaPlayback playback) {
    switch (playback) {
    case MediaPlayback::Playing:
        return QStringLiteral("Playing");
    case MediaPlayback::Paused:
        return QStringLiteral("Paused");
    case MediaPlayback::Stopped:
        break;
    }
    return QStringLiteral("Stopped");
}

QString repeatName(MediaRepeat repeat) {
    switch (repeat) {
    case MediaRepeat::Track:
        return QStringLiteral("Track");
    case MediaRepeat::All:
        return QStringLiteral("Playlist");
    case MediaRepeat::Off:
        break;
    }
    return QStringLiteral("None");
}

/// The `Metadata` dictionary: the keys of the MPRIS and xesam vocabularies, with the types they
/// are specified with. Without a track, only the "no track" id (as the standard wants).
QVariantMap metadataOf(const MediaSessionState& state) {
    QVariantMap map;
    if (!state.hasTrack) {
        map.insert(QStringLiteral("mpris:trackid"), QVariant::fromValue(QDBusObjectPath(kNoTrack)));
        return map;
    }
    const MediaTrackInfo& track = state.track;
    map.insert(QStringLiteral("mpris:trackid"),
               QVariant::fromValue(QDBusObjectPath(MprisService::trackPath(track.id))));
    if (track.lengthUs > 0) {
        map.insert(QStringLiteral("mpris:length"), static_cast<qlonglong>(track.lengthUs));
    }
    if (!track.artFile.isEmpty()) {
        map.insert(QStringLiteral("mpris:artUrl"),
                   QUrl::fromLocalFile(track.artFile).toString(QUrl::FullyEncoded));
    }
    if (!track.title.isEmpty()) {
        map.insert(QStringLiteral("xesam:title"), track.title);
    }
    if (!track.artists.isEmpty()) {
        map.insert(QStringLiteral("xesam:artist"), track.artists);
    }
    if (!track.album.isEmpty()) {
        map.insert(QStringLiteral("xesam:album"), track.album);
    }
    if (!track.albumArtists.isEmpty()) {
        map.insert(QStringLiteral("xesam:albumArtist"), track.albumArtists);
    }
    if (!track.genres.isEmpty()) {
        map.insert(QStringLiteral("xesam:genre"), track.genres);
    }
    if (track.trackNumber > 0) {
        map.insert(QStringLiteral("xesam:trackNumber"), track.trackNumber);
    }
    if (track.discNumber > 0) {
        map.insert(QStringLiteral("xesam:discNumber"), track.discNumber);
    }
    if (track.url.isValid()) {
        map.insert(QStringLiteral("xesam:url"), track.url.toString(QUrl::FullyEncoded));
    }
    return map;
}

} // namespace

// ---- org.mpris.MediaPlayer2 ---------------------------------------------------------------------

class MprisRootAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit)
    Q_PROPERTY(bool CanRaise READ canRaise)
    Q_PROPERTY(bool CanSetFullscreen READ canSetFullscreen)
    Q_PROPERTY(bool HasTrackList READ hasTrackList)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes)

public:
    MprisRootAdaptor(MprisService* owner, QObject* parent)
        : QDBusAbstractAdaptor(parent), m_owner(owner) {
        setAutoRelaySignals(false);
    }

    bool canQuit() const { return true; }
    bool canRaise() const { return true; }
    bool canSetFullscreen() const { return false; }
    bool hasTrackList() const { return false; }
    QString identity() const { return QStringLiteral("PULSE"); }
    QString desktopEntry() const { return m_owner->m_desktopEntry; }
    QStringList supportedUriSchemes() const { return {QStringLiteral("file")}; }
    QStringList supportedMimeTypes() const {
        return {QStringLiteral("audio/mpeg"),         QStringLiteral("audio/flac"),
                QStringLiteral("audio/x-flac"),       QStringLiteral("audio/ogg"),
                QStringLiteral("audio/x-vorbis+ogg"), QStringLiteral("audio/opus"),
                QStringLiteral("audio/mp4"),          QStringLiteral("audio/x-m4a"),
                QStringLiteral("audio/aac"),          QStringLiteral("audio/wav"),
                QStringLiteral("audio/x-wav"),        QStringLiteral("audio/x-ms-wma")};
    }

public slots:
    void Raise() { emit m_owner->raiseRequested(); }
    void Quit() { emit m_owner->quitRequested(); }

private:
    MprisService* m_owner;
};

// ---- org.mpris.MediaPlayer2.Player --------------------------------------------------------------

class MprisPlayerAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(QString LoopStatus READ loopStatus WRITE setLoopStatus)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(bool Shuffle READ shuffle WRITE setShuffle)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double MinimumRate READ minimumRate)
    Q_PROPERTY(double MaximumRate READ maximumRate)
    Q_PROPERTY(bool CanGoNext READ canGoNext)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious)
    Q_PROPERTY(bool CanPlay READ canPlay)
    Q_PROPERTY(bool CanPause READ canPause)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ canControl)

public:
    MprisPlayerAdaptor(MprisService* owner, QObject* parent)
        : QDBusAbstractAdaptor(parent), m_owner(owner) {
        setAutoRelaySignals(false);
    }

    QString playbackStatus() const { return playbackName(m_owner->m_state.playback); }
    QString loopStatus() const { return repeatName(m_owner->m_state.repeat); }
    void setLoopStatus(const QString& value) {
        if (value == QLatin1String("None")) {
            emit m_owner->repeatRequested(MediaRepeat::Off);
        } else if (value == QLatin1String("Track")) {
            emit m_owner->repeatRequested(MediaRepeat::Track);
        } else if (value == QLatin1String("Playlist")) {
            emit m_owner->repeatRequested(MediaRepeat::All);
        }
    }
    double rate() const { return 1.0; }
    void setRate(double /*rate*/) {} // only 1 is supported (`MinimumRate` = `MaximumRate`)
    bool shuffle() const { return m_owner->m_state.shuffle; }
    void setShuffle(bool value) { emit m_owner->shuffleRequested(value); }
    QVariantMap metadata() const { return metadataOf(m_owner->m_state); }
    double volume() const { return m_owner->m_state.volume; }
    void setVolume(double value) { emit m_owner->volumeRequested(value); }
    qlonglong position() const { return m_owner->m_position; }
    double minimumRate() const { return 1.0; }
    double maximumRate() const { return 1.0; }
    bool canGoNext() const { return m_owner->m_state.canGoNext; }
    bool canGoPrevious() const { return m_owner->m_state.canGoPrevious; }
    bool canPlay() const { return m_owner->m_state.canPlay; }
    bool canPause() const { return m_owner->m_state.canPause; }
    bool canSeek() const { return m_owner->m_state.canSeek; }
    bool canControl() const { return true; }

    void announceSeeked(qint64 us) { emit Seeked(us); }

public slots:
    void Next() { emit m_owner->nextRequested(); }
    void Previous() { emit m_owner->previousRequested(); }
    void Pause() { emit m_owner->pauseRequested(); }
    void PlayPause() { emit m_owner->playPauseRequested(); }
    void Stop() { emit m_owner->stopRequested(); }
    void Play() { emit m_owner->playRequested(); }
    void Seek(qlonglong offset) { emit m_owner->seekRequested(offset); }
    void SetPosition(const QDBusObjectPath& trackId, qlonglong position) {
        const QString path = trackId.path();
        if (path.startsWith(kTrackPrefix)) {
            emit m_owner->positionRequested(path.mid(kTrackPrefix.size()), position);
        }
    }
    void OpenUri(const QString& uri) {
        // A file of this machine: `file:///path` or `file://localhost/path`, nothing remote.
        const QUrl url(uri);
        const bool here = url.host().isEmpty() || url.host() == QLatin1String("localhost");
        if (url.scheme() == QLatin1String("file") && here && !url.path().isEmpty()) {
            emit m_owner->openRequested(QUrl::fromLocalFile(url.path())); // without the host
        }
    }

signals:
    void Seeked(qlonglong position);

private:
    MprisService* m_owner;
};

// ---- MprisService -------------------------------------------------------------------------------

MprisService::MprisService(QString desktopEntry, QString busName, QObject* parent)
    : MediaSession(parent), m_desktopEntry(std::move(desktopEntry)) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qCInfo(lcMpris) << "no session bus: the media controls of the desktop are not served";
        return;
    }
    m_object = new QObject(this);
    m_rootAdaptor = new MprisRootAdaptor(this, m_object);
    m_playerAdaptor = new MprisPlayerAdaptor(this, m_object);
    if (!bus.registerObject(kObjectPath, m_object, QDBusConnection::ExportAdaptors)) {
        qCWarning(lcMpris) << "could not export the media player:" << bus.lastError();
        return;
    }
    // The name is first come, first served; a second PULSE takes the standard "instance" name.
    const QString wanted = busName.isEmpty() ? kBusPrefix + QStringLiteral("pulse") : busName;
    const QString fallback =
        wanted + QStringLiteral(".instance") + QString::number(QCoreApplication::applicationPid());
    for (const QString& name : {wanted, fallback}) {
        if (bus.registerService(name)) {
            m_service = name;
            break;
        }
    }
    if (m_service.isEmpty()) {
        qCWarning(lcMpris) << "could not take a name on the bus:" << bus.lastError();
        bus.unregisterObject(kObjectPath);
    }
}

MprisService::~MprisService() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        if (!m_service.isEmpty()) {
            bus.unregisterService(m_service);
        }
        bus.unregisterObject(kObjectPath);
    }
}

bool MprisService::active() const {
    return !m_service.isEmpty();
}

QString MprisService::serviceName() const {
    return m_service;
}

QString MprisService::trackPath(const QString& id) {
    return kTrackPrefix + id;
}

void MprisService::sendPropertiesChanged(const QString& interface,
                                         const QVariantMap& changed) const {
    if (changed.isEmpty() || !active()) {
        return;
    }
    QDBusMessage signal =
        QDBusMessage::createSignal(kObjectPath, QStringLiteral("org.freedesktop.DBus.Properties"),
                                   QStringLiteral("PropertiesChanged"));
    signal << interface << changed << QStringList();
    QDBusConnection::sessionBus().send(signal);
}

void MprisService::setState(const MediaSessionState& state) {
    if (state == m_state) {
        return;
    }
    const MediaSessionState old = m_state;
    m_state = state;
    if (!active()) {
        return;
    }
    QVariantMap changed;
    if (state.playback != old.playback) {
        changed.insert(QStringLiteral("PlaybackStatus"), playbackName(state.playback));
    }
    if (state.repeat != old.repeat) {
        changed.insert(QStringLiteral("LoopStatus"), repeatName(state.repeat));
    }
    if (state.shuffle != old.shuffle) {
        changed.insert(QStringLiteral("Shuffle"), state.shuffle);
    }
    if (state.volume != old.volume) {
        changed.insert(QStringLiteral("Volume"), state.volume);
    }
    if (state.hasTrack != old.hasTrack || (state.hasTrack && state.track != old.track)) {
        changed.insert(QStringLiteral("Metadata"), metadataOf(state));
    }
    const auto flag = [&changed](const char* name, bool now, bool before) {
        if (now != before) {
            changed.insert(QString::fromLatin1(name), now);
        }
    };
    flag("CanGoNext", state.canGoNext, old.canGoNext);
    flag("CanGoPrevious", state.canGoPrevious, old.canGoPrevious);
    flag("CanPlay", state.canPlay, old.canPlay);
    flag("CanPause", state.canPause, old.canPause);
    flag("CanSeek", state.canSeek, old.canSeek);
    sendPropertiesChanged(kPlayerInterface, changed);
}

void MprisService::setPosition(qint64 us) {
    m_position = std::max<qint64>(us, 0);
}

void MprisService::announceSeek(qint64 us) {
    m_position = std::max<qint64>(us, 0);
    if (m_playerAdaptor != nullptr && active()) {
        m_playerAdaptor->announceSeeked(m_position);
    }
}

} // namespace pulse::platform

#include "MprisService.moc"
