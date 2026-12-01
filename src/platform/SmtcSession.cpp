#include "platform/SmtcSession.h"

#include <QElapsedTimer>
#include <QUrl>

#include <algorithm>
#include <cstdlib>

namespace pulse::platform {

namespace {

std::function<qint64()> monotonicClock() {
    static QElapsedTimer timer = [] {
        QElapsedTimer t;
        t.start();
        return t;
    }();
    return [] { return timer.elapsed(); };
}

} // namespace

SmtcSession::SmtcSession(SmtcBackend& backend, std::function<qint64()> clock, QObject* parent)
    : MediaSession(parent), m_backend(backend),
      m_clock(clock ? std::move(clock) : monotonicClock()) {
    connect(&m_backend, &SmtcBackend::buttonPressed, this, &SmtcSession::onButton);
    connect(&m_backend, &SmtcBackend::positionRequested, this, [this](qint64 us) {
        // Only for the track that is loaded (the controller checks the id again).
        if (m_state.hasTrack) {
            emit positionRequested(m_state.track.id, us);
        }
    });
    connect(&m_backend, &SmtcBackend::repeatRequested, this, &MediaSession::repeatRequested);
    connect(&m_backend, &SmtcBackend::shuffleRequested, this, &MediaSession::shuffleRequested);
}

SmtcSession::~SmtcSession() = default;

bool SmtcSession::active() const {
    return m_backend.available();
}

SmtcDisplay SmtcSession::displayOf(const MediaSessionState& state) {
    SmtcDisplay d;
    if (!state.hasTrack) {
        return d; // Closed, every button off
    }
    switch (state.playback) {
    case MediaPlayback::Playing:
        d.status = SmtcStatus::Playing;
        break;
    case MediaPlayback::Paused:
        d.status = SmtcStatus::Paused;
        break;
    case MediaPlayback::Stopped:
        d.status = SmtcStatus::Stopped;
        break;
    }
    d.canPlay = state.canPlay;
    d.canPause = state.canPause;
    d.canStop = state.playback != MediaPlayback::Stopped;
    d.canNext = state.canGoNext;
    d.canPrevious = state.canGoPrevious;
    const MediaTrackInfo& t = state.track;
    d.title = t.title;
    d.artist = t.artists.join(QStringLiteral(", "));
    d.albumTitle = t.album;
    d.albumArtist = t.albumArtists.join(QStringLiteral(", "));
    d.genres = t.genres;
    d.trackNumber = std::max(0, t.trackNumber);
    if (!t.artFile.isEmpty()) {
        d.artUrl = QString::fromLatin1(QUrl::fromLocalFile(t.artFile).toEncoded());
    }
    d.repeat = state.repeat;
    d.shuffle = state.shuffle;
    return d;
}

void SmtcSession::setState(const MediaSessionState& state) {
    const bool trackChanged = state.hasTrack != m_state.hasTrack ||
                              (state.hasTrack && state.track.id != m_state.track.id);
    const bool slider = trackChanged || state.playback != m_state.playback ||
                        state.canSeek != m_state.canSeek ||
                        (state.hasTrack && state.track.lengthUs != m_state.track.lengthUs);
    m_state = state;
    if (trackChanged) {
        m_position = 0; // the player says where the new one is right after
    }

    const SmtcDisplay display = displayOf(state);
    if (!m_displaySent || display != m_display) {
        m_display = display;
        m_displaySent = true;
        m_backend.setDisplay(display);
    }
    if (slider || !m_timelineSent) {
        sendTimeline(m_position);
    }
}

qint64 SmtcSession::extrapolated() const {
    if (m_state.playback != MediaPlayback::Playing) {
        return m_timeline.positionUs;
    }
    return m_timeline.positionUs + (m_clock() - m_timelineAtMs) * 1000;
}

void SmtcSession::setPosition(qint64 us) {
    m_position = us;
    if (!m_timelineSent || std::llabs(us - extrapolated()) > kDriftUs) {
        sendTimeline(us);
    }
}

void SmtcSession::announceSeek(qint64 us) {
    m_position = us;
    sendTimeline(us);
}

void SmtcSession::sendTimeline(qint64 positionUs) {
    SmtcTimeline timeline;
    if (m_state.hasTrack) {
        timeline.lengthUs = std::max<qint64>(0, m_state.track.lengthUs);
        timeline.positionUs = std::clamp<qint64>(positionUs, 0, timeline.lengthUs);
        timeline.canSeek = m_state.canSeek && timeline.lengthUs > 0;
    }
    // The moment is taken even when the numbers are the same: Windows extrapolates from the
    // last time it was told.
    m_timeline = timeline;
    m_timelineAtMs = m_clock();
    m_timelineSent = true;
    m_backend.setTimeline(timeline);
}

void SmtcSession::onButton(SmtcButton button) {
    switch (button) {
    case SmtcButton::Play:
        emit playRequested();
        break;
    case SmtcButton::Pause:
        emit pauseRequested();
        break;
    case SmtcButton::Stop:
        emit stopRequested();
        break;
    case SmtcButton::Next:
        emit nextRequested();
        break;
    case SmtcButton::Previous:
        emit previousRequested();
        break;
    }
}

} // namespace pulse::platform
