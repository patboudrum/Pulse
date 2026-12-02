#include "ui/PlayerController.h"

#include "playlist/MediaFiles.h"
#include "ui/FsPath.h"

#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QQmlEngine>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <vector>

namespace pulse::ui {

namespace {

PlayerController* g_instance = nullptr;

/// Poll period while playing (~30 Hz: smooth enough for a position display).
constexpr int kPollIntervalMs = 33;
/// A pause (or stop, or no file) this long lets the output device rest: no wake-ups for silence.
/// Longer than any pause-resume-seek gesture, so those never pay the few ms of restarting it.
constexpr int kParkDelayMs = 5000;
/// "Previous" restarts the current track when it has played longer than this (classic behaviour).
constexpr double kRestartThresholdSeconds = 3.0;

playback::RepeatMode toQueueMode(PlayerController::RepeatMode mode) {
    switch (mode) {
    case PlayerController::RepeatAll:
        return playback::RepeatMode::All;
    case PlayerController::RepeatOne:
        return playback::RepeatMode::One;
    case PlayerController::RepeatOff:
        break;
    }
    return playback::RepeatMode::Off;
}

/// Translated, user-facing explanation of why @p name could not be opened.
QString loadErrorMessage(audio::LoadError code, const QString& name) {
    switch (code) {
    case audio::LoadError::DeviceUnavailable:
        return PlayerController::tr("No audio output device is available.");
    case audio::LoadError::NotFound:
        return PlayerController::tr("Cannot play “%1”: the file was not found.").arg(name);
    case audio::LoadError::Unreadable:
        return PlayerController::tr("Cannot play “%1”: the file cannot be read.").arg(name);
    case audio::LoadError::NoAudio:
        return PlayerController::tr("Cannot play “%1”: the file contains no audio.").arg(name);
    case audio::LoadError::Unsupported:
    case audio::LoadError::None:
        break;
    }
    return PlayerController::tr("Cannot play “%1”: unsupported or damaged audio file.").arg(name);
}

} // namespace

PlayerController::PlayerController(std::unique_ptr<audio::AudioEngine> engine, QObject* parent)
    : QObject(parent), m_engine(std::move(engine)) {
    g_instance = this;
    m_timer.setInterval(kPollIntervalMs);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &PlayerController::refresh);
    m_parkTimer.setSingleShot(true);
    m_parkTimer.setInterval(kParkDelayMs);
    connect(&m_parkTimer, &QTimer::timeout, this, [this] {
        if (m_state != Playing) {
            m_engine->parkOutput();
        }
    });
    m_parkTimer.start(); // nothing is playing yet
    if (!m_engine->isReady()) {
        qWarning("Audio output unavailable: %s", m_engine->deviceError().c_str());
        m_error = tr("No audio output device is available.");
    }
    if (m_engine->outputFallback()) {
        qWarning("The chosen audio output was not found: using the system default");
    }
    m_audioAvailable = m_engine->isReady();
    m_activeDevice = outputDevice();
    m_activeFallback = m_engine->outputFallback();
    refreshOutputDevices();
}

PlayerController::~PlayerController() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
}

PlayerController* PlayerController::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        // The application owns the instance: the engine must not delete it.
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

double PlayerController::volume() const {
    return m_volume;
}

double PlayerController::gainForVolume(double volume) {
    const double knob = std::isnan(volume) ? 0.0 : std::clamp(volume, 0.0, 1.0);
    return knob * knob;
}

double PlayerController::balance() const {
    return static_cast<double>(m_engine->balance());
}

void PlayerController::setVolume(double volume) {
    if (std::isnan(volume)) {
        return;
    }
    const double clamped = std::clamp(volume, 0.0, 1.0);
    if (clamped == m_volume) {
        return;
    }
    m_volume = clamped;
    if (!m_muted) {
        m_engine->setVolume(static_cast<float>(gainForVolume(clamped)));
    }
    emit volumeChanged();
}

void PlayerController::setMuted(bool muted) {
    if (muted == m_muted) {
        return;
    }
    m_muted = muted;
    m_engine->setVolume(muted ? 0.0F : static_cast<float>(gainForVolume(m_volume)));
    emit mutedChanged();
}

void PlayerController::setBalance(double balance) {
    if (std::isnan(balance)) {
        return;
    }
    const auto clamped = static_cast<float>(std::clamp(balance, -1.0, 1.0));
    if (clamped == m_engine->balance()) {
        return;
    }
    m_engine->setBalance(clamped);
    emit balanceChanged();
}

QString PlayerController::title() const {
    if (!m_meta.title.empty()) {
        return QString::fromStdString(m_meta.title);
    }
    return QFileInfo(m_source).completeBaseName();
}

QString PlayerController::artist() const {
    return QString::fromStdString(m_meta.artist);
}

QString PlayerController::album() const {
    return QString::fromStdString(m_meta.album);
}

PlayerController::RepeatMode PlayerController::repeat() const {
    switch (m_queue.repeat()) {
    case playback::RepeatMode::All:
        return RepeatAll;
    case playback::RepeatMode::One:
        return RepeatOne;
    case playback::RepeatMode::Off:
        break;
    }
    return RepeatOff;
}

int PlayerController::currentIndex() const {
    const auto current = m_queue.current();
    // A loaded track that was removed from the list is no row of it.
    return m_engine->hasMedia() && current && m_here.index >= 0 ? static_cast<int>(*current) : -1;
}

bool PlayerController::hasNext() const {
    return m_queue.peekNext(playback::Advance::Manual).has_value();
}

void PlayerController::setShuffle(bool enabled) {
    if (enabled == m_queue.shuffle()) {
        return;
    }
    m_queue.setShuffle(enabled);
    emit shuffleChanged();
    emit queueChanged();
    scheduleNext(); // what follows has changed
}

void PlayerController::setRepeat(RepeatMode mode) {
    if (mode == repeat()) {
        return;
    }
    m_queue.setRepeat(toQueueMode(mode));
    emit repeatChanged();
    emit queueChanged();
    scheduleNext();
}

bool PlayerController::open(const QUrl& file) {
    return setQueue({file}, 0);
}

bool PlayerController::setQueue(const QList<QUrl>& files, int startIndex) {
    if (startIndex < 0 || startIndex >= files.size()) {
        return false;
    }
    QStringList tracks;
    tracks.reserve(files.size());
    for (const QUrl& file : files) {
        tracks.append(file.isLocalFile() ? file.toLocalFile() : file.toString());
    }

    const QStringList oldTracks = m_tracks;
    const playback::PlayQueue oldQueue = m_queue;
    m_tracks = tracks;
    m_queue.reset(static_cast<std::size_t>(tracks.size()));
    m_queue.select(static_cast<std::size_t>(startIndex));
    if (!activate(static_cast<std::size_t>(startIndex))) {
        m_tracks = oldTracks; // playback and queue are untouched
        m_queue = oldQueue;
        return false;
    }
    emit tracksReset();
    emit queueChanged();
    refresh();
    return true;
}

void PlayerController::enqueue(const QList<QUrl>& files) {
    if (files.isEmpty()) {
        return;
    }
    const int first = static_cast<int>(m_tracks.size());
    for (const QUrl& file : files) {
        m_tracks.append(file.isLocalFile() ? file.toLocalFile() : file.toString());
    }
    m_queue.append(static_cast<std::size_t>(files.size()));
    emit tracksInserted(first, static_cast<int>(files.size()));
    emit queueChanged();
    scheduleNext(); // the new tracks may be what follows now
}

playlist::ExpandResult PlayerController::expandSources(const QList<QUrl>& sources, bool audioOnly) {
    QStringList paths;
    for (const QUrl& source : sources) {
        if (source.isLocalFile()) {
            paths.append(source.toLocalFile());
        }
    }
    playlist::ExpandResult found = playlist::expandPaths(paths, audioOnly);
    if (found.files.isEmpty()) {
        setError(sources.isEmpty() ? tr("Nothing to open.")
                                   : tr("No audio file was found in what was given."));
    }
    return found;
}

void PlayerController::reportOutcome(const playlist::ExpandResult& found) {
    if (found.truncated) {
        setError(tr("Only the first %1 files were added: the selection holds more.")
                     .arg(found.files.size()));
    } else if (found.skippedInPlaylists == 1) {
        setError(tr("1 playlist entry was skipped (missing file, stream or unreadable playlist)."));
    } else if (found.skippedInPlaylists > 1) {
        setError(tr("%1 playlist entries were skipped (missing files, streams or unreadable "
                    "playlists).")
                     .arg(found.skippedInPlaylists));
    }
}

QList<QUrl> PlayerController::toUrls(const QStringList& files) {
    QList<QUrl> urls;
    urls.reserve(files.size());
    for (const QString& file : files) {
        urls.append(QUrl::fromLocalFile(file));
    }
    return urls;
}

bool PlayerController::openMedia(const QList<QUrl>& sources, bool audioOnly) {
    const playlist::ExpandResult found = expandSources(sources, audioOnly);
    if (found.files.isEmpty() || !setQueue(toUrls(found.files), 0)) {
        return false;
    }
    play();
    reportOutcome(found);
    return true;
}

int PlayerController::addMedia(const QList<QUrl>& sources, bool audioOnly) {
    const playlist::ExpandResult found = expandSources(sources, audioOnly);
    if (found.files.isEmpty()) {
        return 0;
    }
    const bool startNow = !m_engine->hasMedia();
    const int first = static_cast<int>(m_tracks.size());
    enqueue(toUrls(found.files));
    if (startNow) {
        // Idle: begin with what was just added, not with older entries that may be there (left
        // behind by an earlier failure).
        playIndex(first);
    }
    reportOutcome(found);
    return static_cast<int>(found.files.size());
}

QString PlayerController::trackPath(int index) const {
    return index >= 0 && index < m_tracks.size() ? m_tracks.at(index) : QString();
}

void PlayerController::restoreTracks(const QStringList& paths) {
    if (paths.isEmpty() || m_engine->hasMedia()) {
        return;
    }
    m_tracks = paths;
    m_queue.reset(static_cast<std::size_t>(paths.size()));
    emit tracksReset();
    emit queueChanged();
}

bool PlayerController::savePlaylist(const QUrl& file,
                                    const QList<playlist::PlaylistEntry>& entries) {
    if (!file.isLocalFile()) {
        setError(tr("Playlists can only be saved to a local file."));
        return false;
    }
    const QString path = file.toLocalFile();
    const playlist::WriteResult written = playlist::writePlaylist(path, entries);
    if (!written.ok()) {
        setError(tr("Cannot save the playlist to “%1”.").arg(QFileInfo(path).fileName()));
        return false;
    }
    if (written.omitted > 0) {
        setError(tr("Tracks left out of the playlist file (a line break in their name): %1.")
                     .arg(written.omitted));
    } else {
        setError({});
    }
    return true;
}

template <typename Map> void PlayerController::renumberRefs(Map newIndex) {
    for (TrackRef* ref : {&m_here, &m_before, &m_after}) {
        if (ref->index >= 0) {
            ref->index = newIndex(ref->index);
        }
    }
}

void PlayerController::removeTracks(const QList<int>& rows) {
    std::vector<std::size_t> indices;
    indices.reserve(static_cast<std::size_t>(rows.size()));
    for (const int row : rows) {
        if (row >= 0 && row < m_tracks.size()) {
            indices.push_back(static_cast<std::size_t>(row));
        }
    }
    std::sort(indices.begin(), indices.end());
    indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
    if (indices.empty()) {
        return;
    }
    syncTrack(); // the bookkeeping below must describe the track that is really being heard

    QList<int> removed;
    removed.reserve(static_cast<qsizetype>(indices.size()));
    for (const std::size_t index : indices) {
        removed.append(static_cast<int>(index));
    }
    m_queue.remove(indices);
    renumberRefs([&removed](int old) {
        const auto before = std::lower_bound(removed.begin(), removed.end(), old);
        if (before != removed.end() && *before == old) {
            return -1; // taken out, but still loaded / prepared: it plays on as a ghost
        }
        return old - static_cast<int>(before - removed.begin());
    });
    for (auto row = removed.rbegin(); row != removed.rend(); ++row) {
        m_tracks.removeAt(*row);
    }
    emit tracksRemoved(removed);
    emit queueChanged();
    scheduleNext(); // what follows may have changed (or gone)
}

bool PlayerController::reorderTracks(const QList<int>& permutation) {
    if (permutation.size() != m_tracks.size()) {
        return false;
    }
    std::vector<std::size_t> order;
    order.reserve(static_cast<std::size_t>(permutation.size()));
    bool identity = true;
    for (qsizetype position = 0; position < permutation.size(); ++position) {
        const int old = permutation.at(position);
        if (old < 0) {
            return false;
        }
        order.push_back(static_cast<std::size_t>(old));
        identity = identity && old == position;
    }
    syncTrack();
    if (!m_queue.reorder(order)) {
        return false;
    }
    if (identity) {
        return true;
    }
    QStringList tracks;
    tracks.reserve(m_tracks.size());
    QList<int> newIndex(permutation.size(), -1);
    for (qsizetype position = 0; position < permutation.size(); ++position) {
        tracks.append(m_tracks.at(permutation.at(position)));
        newIndex[permutation.at(position)] = static_cast<int>(position);
    }
    m_tracks = tracks;
    renumberRefs([&newIndex](int old) { return newIndex.at(old); });
    emit tracksReordered(permutation);
    emit queueChanged();
    scheduleNext(); // the track that follows may be another one now
    return true;
}

bool PlayerController::playIndex(int index) {
    if (index < 0 || index >= m_tracks.size()) {
        return false;
    }
    syncTrack();
    const playback::PlayQueue snapshot = m_queue;
    m_queue.select(static_cast<std::size_t>(index));
    if (!activate(static_cast<std::size_t>(index))) {
        m_queue = snapshot;
        return false;
    }
    m_engine->play();
    refresh();
    return true;
}

void PlayerController::next() {
    syncTrack();
    const bool keepPlaying = m_state == Playing;
    advanceAndLoad(playback::Advance::Manual, keepPlaying);
    refresh();
}

void PlayerController::previous() {
    syncTrack();
    if (!m_engine->hasMedia()) {
        return;
    }
    if (m_engine->positionSeconds() > kRestartThresholdSeconds || !m_queue.peekPrevious()) {
        seek(0.0);
        return;
    }
    const bool keepPlaying = m_state == Playing;
    const playback::PlayQueue snapshot = m_queue;
    const auto target = m_queue.previous();
    if (target && activate(*target)) {
        if (keepPlaying) {
            m_engine->play();
        }
    } else {
        m_queue = snapshot;
    }
    refresh();
}

bool PlayerController::advanceAndLoad(playback::Advance how, bool play) {
    const playback::PlayQueue snapshot = m_queue;
    for (std::size_t attempt = 0; attempt < m_queue.size(); ++attempt) {
        const auto target = m_queue.next(how);
        if (!target) {
            break;
        }
        if (activate(*target)) {
            if (play) {
                m_engine->play();
            }
            return true;
        }
        // Unplayable (the error is set): move on to the one after it, as a user would.
        how = playback::Advance::Manual;
    }
    m_queue = snapshot;
    return false;
}

bool PlayerController::activate(std::size_t index) {
    const QString path = m_tracks.at(static_cast<qsizetype>(index));
    const auto result = m_engine->load(toFilesystemPath(path));
    if (!result.ok) {
        qWarning("Cannot open '%s': %s", qPrintable(path), result.error.c_str());
        setError(loadErrorMessage(result.code, QFileInfo(path).fileName()));
        return false;
    }
    setError({});
    m_serial = result.serial;
    m_here = {result.serial, static_cast<int>(index), path}; // the engine forgot its prepared track
    m_before = {};
    m_after = {};
    showTrack(path);
    scheduleNext();
    return true;
}

void PlayerController::showTrack(const QString& path) {
    m_source = path;
    // Tags are informational: a file TagLib cannot read still plays (title falls back to the name).
    m_meta = metadata::readMetadata(toFilesystemPath(path)).value_or(metadata::TrackMetadata{});
    m_duration = m_engine->durationSeconds();
    emit mediaChanged();
    emit queueChanged();
}

void PlayerController::scheduleNext() {
    if (!m_engine->hasMedia()) {
        return;
    }
    const auto target = m_queue.peekNext(playback::Advance::Natural);
    if (!target) {
        if (m_engine->cancelNext()) {
            m_after = {};
        }
        return;
    }
    const QString path = m_tracks.at(static_cast<qsizetype>(*target));
    const auto result = m_engine->prepareNext(toFilesystemPath(path));
    switch (result.status) {
    case audio::NextStatus::Ready:
        m_after = {result.serial, static_cast<int>(*target), path};
        break;
    case audio::NextStatus::Failed:
        // Not an error yet: the file may be fixed by the time its turn comes. It is reported when
        // the queue reaches it (and skipped then), at the cost of a gap before it.
        qWarning("Cannot prepare '%s': %s", qPrintable(path), result.error.c_str());
        m_after = {};
        break;
    case audio::NextStatus::TooLate:
        break; // the engine is already committed to its successor: keep following it
    }
}

void PlayerController::syncTrack() {
    const std::uint64_t serial = m_engine->currentSerial();
    if (serial == m_serial) {
        return;
    }
    m_serial = serial;
    if (serial != 0 && serial == m_after.serial) { // playback crossed into the prepared track
        m_before = m_here;
        m_here = m_after;
        m_after = {};
    } else if (serial != 0 && serial == m_before.serial) { // a seek went back into the previous one
        m_after = m_here;
        m_here = m_before;
        m_before = {};
    } else {
        return; // not a track we know of: the next load resynchronises
    }

    // A track that was taken out of the queue after the engine committed to it (the last moments of
    // its predecessor) plays on without a place in the queue: the queue stays where it is, which
    // is what leads to the entry that would have followed it.
    if (m_here.index >= 0) {
        const auto index = static_cast<std::size_t>(m_here.index);
        if (m_queue.current() != index) {
            if (m_queue.peekNext(playback::Advance::Natural) == index) {
                m_queue.next(playback::Advance::Natural);
            } else if (m_queue.peekPrevious() == index) {
                m_queue.previous();
            } else {
                m_queue.advanceTo(index); // the mode changed after the engine had committed to it
            }
        }
    }
    showTrack(m_here.path);
    scheduleNext();
}

void PlayerController::play() {
    syncTrack();
    if (!m_engine->hasMedia()) {
        // Nothing loaded yet, but tracks were queued: start from the first one.
        if (advanceAndLoad(playback::Advance::Manual, true)) {
            refresh();
        }
        return;
    }
    m_engine->play();
    refresh();
}

void PlayerController::pause() {
    syncTrack();
    m_engine->pause();
    refresh();
}

void PlayerController::togglePlayPause() {
    if (m_engine->state() == audio::PlaybackState::Playing) {
        pause();
    } else {
        play();
    }
}

void PlayerController::stop() {
    syncTrack();
    m_engine->stop();
    scheduleNext(); // rewinding makes a successor possible again if the track had been completed
    refresh();
}

void PlayerController::seek(double seconds) {
    syncTrack();
    m_engine->seek(seconds);
    scheduleNext();
    refresh();
    emit seeked(m_position);
}

void PlayerController::refresh() {
    if (m_engine->outputLost()) {
        recoverLostOutput();
    }
    syncTrack();
    if (m_engine->consumeFinished()) {
        // The engine ran out of audio. With a successor prepared that cannot happen; it does at
        // the end of the queue, or when the successor could not be prepared in time or at all.
        const bool more = m_queue.peekNext(playback::Advance::Natural).has_value();
        if (!more || !advanceAndLoad(playback::Advance::Natural, true)) {
            m_engine->stop(); // rewind to 0, like a classic player after the last track
            scheduleNext();   // (repeat or queue edits may give it a successor again)
            emit finished();
        }
    }

    const State state = [this] {
        switch (m_engine->state()) {
        case audio::PlaybackState::Playing:
            return Playing;
        case audio::PlaybackState::Paused:
            return Paused;
        case audio::PlaybackState::Stopped:
            break;
        }
        return Stopped;
    }();
    if (state != m_state) {
        m_state = state;
        emit stateChanged();
    }

    // The timer is only needed while audio is flowing; commands refresh once by themselves.
    if (m_state == Playing && !m_timer.isActive()) {
        m_timer.start();
    } else if (m_state != Playing && m_timer.isActive()) {
        m_timer.stop();
    }
    if (m_state == Playing) {
        m_parkTimer.stop();
    } else {
        m_parkTimer.start(); // restarts: the device rests once nothing has happened for a while
    }

    const double position = m_engine->positionSeconds();
    if (std::abs(position - m_position) > 1e-6) {
        m_position = position;
        emit positionChanged();
    }
}

QString PlayerController::outputDevice() const {
    return QString::fromStdString(m_engine->outputDeviceId());
}

void PlayerController::refreshOutputDevices() {
    QVariantList list;
    QVariantMap systemDefault;
    systemDefault.insert(QStringLiteral("id"), QString());
    systemDefault.insert(QStringLiteral("name"), tr("System default"));
    systemDefault.insert(QStringLiteral("isDefault"), true);
    list.append(systemDefault);
    for (const audio::OutputDevice& device : m_engine->outputDevices()) {
        QVariantMap entry;
        entry.insert(QStringLiteral("id"), QString::fromStdString(device.id));
        entry.insert(QStringLiteral("name"), QString::fromUtf8(device.name.c_str()));
        entry.insert(QStringLiteral("isDefault"), device.isDefault);
        list.append(entry);
    }
    if (list != m_outputDevices) {
        m_outputDevices = list;
        emit outputDevicesChanged();
    }
}

bool PlayerController::setOutputDevice(const QString& id) {
    syncTrack(); // so that "the track being heard" is what the queue believes it is
    const auto result = m_engine->setOutputDevice(id.toStdString());
    if (!result.ok) {
        qWarning("Cannot switch audio output: %s", result.error.c_str());
    }
    afterDeviceChange(result);
    if (!result.ok) {
        if (!m_engine->isReady()) {
            setError(tr("No audio output device is available."));
        } else if (!result.mediaLost) {
            setError(tr("Cannot use this audio output. The previous one is still in use."));
        }
        refresh();
        return false;
    }
    if (!result.mediaLost) {
        setError({});
    }
    refresh();
    emit outputDeviceChosen(id);
    return true;
}

void PlayerController::recoverLostOutput() {
    // A device that dies again right after being replaced must not turn this into a busy loop.
    if (m_lastRecovery.isValid() && m_lastRecovery.elapsed() < 2000) {
        return;
    }
    m_lastRecovery.start();
    qWarning("The audio output stopped: switching to the system default");
    const auto result = m_engine->setOutputDevice({});
    afterDeviceChange(result);
    if (!result.ok && !m_engine->isReady()) {
        setError(tr("No audio output device is available."));
    }
}

void PlayerController::afterDeviceChange(const audio::DeviceResult& result) {
    if (result.mediaLost) {
        // The engine could not reopen the file on the new output; try the normal way (which reports
        // the real reason), and make the display say that nothing is loaded if that fails too.
        const int index = m_here.index;
        m_here = m_before = m_after = {};
        if (index < 0 || index >= m_tracks.size() || !activate(static_cast<std::size_t>(index))) {
            m_source.clear();
            m_meta = {};
            m_duration = 0.0;
            emit mediaChanged();
            emit queueChanged();
        }
    } else if (m_engine->hasMedia()) {
        // Same track, same serial; whatever was prepared behind it went with the old pipeline.
        m_serial = m_engine->currentSerial();
        m_before = {};
        m_after = {};
        scheduleNext();
    }

    if (m_engine->isReady() != m_audioAvailable) {
        m_audioAvailable = m_engine->isReady();
        emit audioAvailableChanged();
    }
    const QString device = outputDevice();
    if (device != m_activeDevice || m_engine->outputFallback() != m_activeFallback) {
        m_activeDevice = device;
        m_activeFallback = m_engine->outputFallback();
        emit outputDeviceChanged();
    }
}

void PlayerController::setError(const QString& message) {
    if (message == m_error) {
        return;
    }
    m_error = message;
    emit errorChanged();
}

} // namespace pulse::ui
