#include "ui/MediaSessionController.h"

#include "cover/CoverStore.h"
#include "online/OnlineCache.h"
#include "online/OnlineLookup.h"
#include "ui/OnlineTrack.h"
#include "ui/PlayerController.h"

#include <QFileInfo>
#include <QMetaObject>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace pulse::ui {

namespace {

constexpr double kMicrosPerSecond = 1'000'000.0;

qint64 toMicros(double seconds) {
    return static_cast<qint64>(std::llround(seconds * kMicrosPerSecond));
}

} // namespace

MediaSessionController::MediaSessionController(PlayerController& player,
                                               platform::MediaSession& session,
                                               cover::CoverStore& covers, QObject* parent)
    : QObject(parent), m_player(player), m_session(session), m_covers(covers) {
    m_pool.setMaxThreadCount(1);

    // What the player does goes to the desktop…
    connect(&m_player, &PlayerController::mediaChanged, this,
            &MediaSessionController::onMediaChanged);
    for (const auto signal : {&PlayerController::stateChanged, &PlayerController::queueChanged,
                              &PlayerController::shuffleChanged, &PlayerController::repeatChanged,
                              &PlayerController::volumeChanged}) {
        connect(&m_player, signal, this, &MediaSessionController::schedulePublish);
    }
    connect(&m_player, &PlayerController::positionChanged, this,
            [this] { m_session.setPosition(toMicros(m_player.position())); });
    connect(&m_player, &PlayerController::seeked, this,
            [this](double seconds) { m_session.announceSeek(toMicros(seconds)); });

    // … and what the desktop asks for is done by the player.
    using platform::MediaSession;
    connect(&m_session, &MediaSession::playRequested, &m_player, &PlayerController::play);
    connect(&m_session, &MediaSession::pauseRequested, &m_player, &PlayerController::pause);
    connect(&m_session, &MediaSession::playPauseRequested, &m_player,
            &PlayerController::togglePlayPause);
    connect(&m_session, &MediaSession::stopRequested, &m_player, &PlayerController::stop);
    connect(&m_session, &MediaSession::nextRequested, &m_player, &PlayerController::next);
    connect(&m_session, &MediaSession::previousRequested, &m_player, &PlayerController::previous);
    connect(&m_session, &MediaSession::seekRequested, this,
            &MediaSessionController::onSeekRequested);
    connect(&m_session, &MediaSession::positionRequested, this,
            &MediaSessionController::onPositionRequested);
    connect(&m_session, &MediaSession::volumeRequested, &m_player,
            [this](double volume) { m_player.setVolume(std::clamp(volume, 0.0, 1.0)); });
    connect(&m_session, &MediaSession::shuffleRequested, &m_player, &PlayerController::setShuffle);
    connect(&m_session, &MediaSession::repeatRequested, &m_player,
            [this](platform::MediaRepeat repeat) {
                switch (repeat) {
                case platform::MediaRepeat::Track:
                    m_player.setRepeat(PlayerController::RepeatOne);
                    break;
                case platform::MediaRepeat::All:
                    m_player.setRepeat(PlayerController::RepeatAll);
                    break;
                case platform::MediaRepeat::Off:
                    m_player.setRepeat(PlayerController::RepeatOff);
                    break;
                }
            });
    connect(&m_session, &MediaSession::openRequested, &m_player, [this](const QUrl& url) {
        // A file that is there, and an audio one: not a folder, not a document.
        if (url.isLocalFile() && QFileInfo(url.toLocalFile()).isFile()) {
            m_player.openMedia({url}, true);
        }
    });

    onMediaChanged();
    publish();
    m_session.setPosition(toMicros(m_player.position()));
}

MediaSessionController::~MediaSessionController() {
    ++m_artGeneration; // what the thread is still doing is of no interest any more
    m_pool.waitForDone();
}

void MediaSessionController::setOnlineCache(const online::OnlineCache* cache) {
    m_cache = cache;
    refreshArt();
}

void MediaSessionController::setOnlineEnabled(bool enabled) {
    if (enabled == m_onlineEnabled) {
        return;
    }
    m_onlineEnabled = enabled;
    refreshArt();
}

void MediaSessionController::onMediaChanged() {
    const QString path = m_player.hasMedia() ? m_player.source() : QString();
    if (path != m_path) {
        m_path = path;
        m_trackId = path.isEmpty() ? QString() : QString::number(++m_trackCounter);
        m_artFile.clear();
        refreshArt();
    }
    schedulePublish();
}

void MediaSessionController::refreshArt() {
    const quint64 generation = ++m_artGeneration;
    if (m_path.isEmpty()) {
        return;
    }
    const QString path = m_path;
    const bool askCache = m_onlineEnabled && m_cache != nullptr;
    const online::TrackQuery query = onlineQueryOf(m_player);
    const online::OnlineCache* cache = m_cache;
    cover::CoverStore* store = &m_covers;
    m_pool.start([this, generation, path, askCache, query, cache, store] {
        QString art = store->thumbnailFile(path);
        if (art.isEmpty() && askCache && online::canSearchCover(query)) {
            const online::OnlineCache::CoverEntry entry = cache->cover(query);
            if (entry.state == online::OnlineCache::State::Found) {
                art = store->pathOfThumbnail(entry.thumb);
            }
        }
        QMetaObject::invokeMethod(
            this, [this, generation, path, art] { adoptArt(generation, path, art); },
            Qt::QueuedConnection);
    });
}

void MediaSessionController::adoptArt(quint64 generation, const QString& path,
                                      const QString& artFile) {
    if (generation != m_artGeneration || path != m_path || artFile == m_artFile) {
        return;
    }
    m_artFile = artFile;
    schedulePublish();
}

void MediaSessionController::schedulePublish() {
    if (m_publishScheduled) {
        return;
    }
    m_publishScheduled = true;
    QMetaObject::invokeMethod(
        this,
        [this] {
            m_publishScheduled = false;
            publish();
        },
        Qt::QueuedConnection);
}

platform::MediaSessionState MediaSessionController::currentState() const {
    platform::MediaSessionState state;
    const bool loaded = !m_path.isEmpty();
    const bool hasTracks = loaded || m_player.queueLength() > 0;
    state.hasTrack = loaded;
    if (loaded) {
        const metadata::TrackMetadata& tags = m_player.metadata();
        platform::MediaTrackInfo& track = state.track;
        track.id = m_trackId;
        track.title = m_player.title();
        if (!tags.artist.empty()) {
            track.artists = {QString::fromStdString(tags.artist)};
        }
        track.album = QString::fromStdString(tags.album);
        if (!tags.albumArtist.empty()) {
            track.albumArtists = {QString::fromStdString(tags.albumArtist)};
        }
        if (!tags.genre.empty()) {
            track.genres = {QString::fromStdString(tags.genre)};
        }
        track.artFile = m_artFile;
        track.url = QUrl::fromLocalFile(m_path);
        track.lengthUs = toMicros(m_player.duration());
        track.trackNumber = tags.track;
        track.discNumber = tags.disc;
    }
    switch (m_player.state()) {
    case PlayerController::Playing:
        state.playback = platform::MediaPlayback::Playing;
        break;
    case PlayerController::Paused:
        state.playback = platform::MediaPlayback::Paused;
        break;
    case PlayerController::Stopped:
        break;
    }
    switch (m_player.repeat()) {
    case PlayerController::RepeatOne:
        state.repeat = platform::MediaRepeat::Track;
        break;
    case PlayerController::RepeatAll:
        state.repeat = platform::MediaRepeat::All;
        break;
    case PlayerController::RepeatOff:
        break;
    }
    state.shuffle = m_player.shuffle();
    state.volume = m_player.volume();
    state.canPlay = hasTracks;
    state.canPause = hasTracks;
    state.canGoNext = m_player.hasNext();
    state.canGoPrevious = loaded; // "previous" restarts the track when there is no earlier one
    state.canSeek = loaded && m_player.duration() > 0;
    return state;
}

void MediaSessionController::publish() {
    m_published = currentState();
    m_session.setState(m_published);
    emit published(m_published);
}

void MediaSessionController::onSeekRequested(qint64 offsetUs) {
    if (!m_player.hasMedia() || m_player.duration() <= 0) {
        return;
    }
    const double target = m_player.position() + static_cast<double>(offsetUs) / kMicrosPerSecond;
    if (target < 0) {
        m_player.seek(0.0);
    } else if (target > m_player.duration()) {
        m_player.next(); // the standard: a seek past the end skips to the next track
    } else {
        m_player.seek(target);
    }
}

void MediaSessionController::onPositionRequested(const QString& trackId, qint64 us) {
    if (!m_player.hasMedia() || trackId != m_trackId || us < 0) {
        return;
    }
    const double seconds = static_cast<double>(us) / kMicrosPerSecond;
    if (m_player.duration() <= 0 || seconds > m_player.duration()) {
        return; // the standard: out of the track, ignored
    }
    m_player.seek(seconds);
}

} // namespace pulse::ui
