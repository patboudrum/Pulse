#include "ui/TrackNotifier.h"

#include <QJSEngine>
#include <QQmlEngine>

namespace pulse::ui {

namespace {

TrackNotifier* g_instance = nullptr;

} // namespace

TrackNotifier::TrackNotifier(QObject* parent) : QObject(parent) {
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &TrackNotifier::fire);
    if (g_instance == nullptr) {
        g_instance = this;
    }
}

TrackNotifier::~TrackNotifier() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
}

TrackNotifier* TrackNotifier::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

void TrackNotifier::setEnabled(bool enabled) {
    if (enabled == m_enabled) {
        return;
    }
    m_enabled = enabled;
    if (!m_enabled) {
        m_timer.stop();
    }
    emit enabledChanged();
}

void TrackNotifier::setAppActive(bool active) {
    m_appActive = active;
}

void TrackNotifier::setDelayMs(int ms) {
    m_delayMs = ms < 0 ? 0 : ms;
}

void TrackNotifier::onState(const platform::MediaSessionState& state) {
    m_latest = state; // the cover that arrives later is in the next state of the same track
    if (!state.hasTrack) {
        m_announcedId.clear();
        m_timer.stop();
        return;
    }
    if (state.track.id == m_announcedId) {
        // The same track (paused, resumed, seeked, its cover found): nothing new to say. Whatever
        // is pending is for this track and will use what `m_latest` holds when it fires.
        if (state.playback != platform::MediaPlayback::Playing) {
            m_timer.stop();
        }
        return;
    }
    if (state.playback != platform::MediaPlayback::Playing) {
        return; // loaded but not playing (a track picked while paused, the first one at start-up)
    }
    // A new track is playing.
    m_announcedId = state.track.id;
    if (!m_enabled) {
        return;
    }
    m_timer.start(m_delayMs);
}

void TrackNotifier::fire() {
    if (!m_enabled || m_appActive || !m_latest.hasTrack || m_latest.track.id != m_announcedId ||
        m_latest.playback != platform::MediaPlayback::Playing) {
        return;
    }
    const platform::MediaTrackInfo& track = m_latest.track;
    QString body = track.artists.join(QStringLiteral(", "));
    if (!track.album.isEmpty()) {
        body += (body.isEmpty() ? QString() : QStringLiteral("\n")) + track.album;
    }
    emit notificationRequested(track.title, body, track.artFile);
}

} // namespace pulse::ui
