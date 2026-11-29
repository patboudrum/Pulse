#include "ui/WaveformController.h"

#include "audio/WaveformAnalyzer.h"
#include "ui/FsPath.h"
#include "ui/PlayerController.h"

#include <QJSEngine>
#include <QMetaObject>

#include <algorithm>

namespace pulse::ui {

namespace {

WaveformController* g_instance = nullptr;

} // namespace

WaveformController::WaveformController(PlayerController& player, QObject* parent)
    : QObject(parent), m_player(player) {
    g_instance = this;
    m_pool.setMaxThreadCount(1); // one track at a time; a newer request makes an older answer stale
    connect(&m_player, &PlayerController::mediaChanged, this, &WaveformController::onMediaChanged);
    m_path = m_player.hasMedia() ? m_player.source() : QString();
}

WaveformController::~WaveformController() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
    // The job posts its answer to this object: tell it to stop and wait for it before any member
    // goes.
    ++m_generation;
    if (m_cancel) {
        m_cancel->store(true);
    }
    m_pool.waitForDone();
}

WaveformController* WaveformController::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

QString WaveformController::state() const {
    switch (m_state) {
    case State::Analysing:
        return QStringLiteral("analysing");
    case State::Ready:
        return QStringLiteral("ready");
    case State::Failed:
        return QStringLiteral("failed");
    case State::Idle:
        break;
    }
    return QStringLiteral("idle");
}

void WaveformController::setState(State state) {
    if (state == m_state) {
        return;
    }
    m_state = state;
    emit stateChanged();
}

void WaveformController::setEnabled(bool enabled) {
    if (enabled == m_enabled) {
        return;
    }
    m_enabled = enabled;
    emit enabledChanged();
    if (m_enabled) {
        lookUp();
    } else if (m_state == State::Analysing) {
        // A hidden module decodes nothing: the job is given up (it starts again when it is shown).
        clear();
    }
}

void WaveformController::onMediaChanged() {
    const QString path = m_player.hasMedia() ? m_player.source() : QString();
    if (path == m_path) {
        return; // the same file again (its tags were read, say): its waveform is still the one
    }
    m_path = path;
    clear();
    lookUp();
}

void WaveformController::clear() {
    ++m_generation; // whatever is being analysed is for another track
    if (m_cancel) {
        m_cancel->store(true);
        m_cancel.reset();
    }
    if (!m_peaks.isEmpty()) {
        m_peaks.clear();
        emit peaksChanged();
    }
    setState(State::Idle);
}

void WaveformController::reload() {
    std::erase_if(m_cache, [this](const auto& entry) { return entry.first == m_path; });
    clear();
    lookUp();
}

const QList<qreal>* WaveformController::cached(const QString& path) const {
    const auto it = std::find_if(m_cache.cbegin(), m_cache.cend(),
                                 [&path](const auto& entry) { return entry.first == path; });
    return it == m_cache.cend() ? nullptr : &it->second;
}

void WaveformController::remember(const QString& path, const QList<qreal>& peaks) {
    std::erase_if(m_cache, [&path](const auto& entry) { return entry.first == path; });
    m_cache.emplace_back(path, peaks);
    while (static_cast<int>(m_cache.size()) > kCacheSize) {
        m_cache.pop_front();
    }
}

void WaveformController::lookUp() {
    if (!m_enabled || m_path.isEmpty() || m_state != State::Idle) {
        return;
    }
    if (const QList<qreal>* kept = cached(m_path)) {
        m_peaks = *kept;
        emit peaksChanged();
        setState(State::Ready);
        return;
    }
    setState(State::Analysing);
    const quint64 generation = ++m_generation;
    const QString path = m_path;
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    m_pool.start([this, generation, path, cancel = m_cancel] {
        QList<qreal> peaks;
        if (const auto waveform = audio::analyzeWaveform(
                toFilesystemPath(path), audio::kWaveformDefaultBuckets, cancel.get())) {
            peaks.reserve(static_cast<qsizetype>(waveform->peaks.size()));
            for (const float v : waveform->peaks) {
                peaks.append(static_cast<qreal>(v));
            }
        }
        QMetaObject::invokeMethod(
            this,
            [this, generation, path, peaks = std::move(peaks)]() mutable {
                adopt(generation, path, std::move(peaks));
            },
            Qt::QueuedConnection);
    });
}

void WaveformController::adopt(quint64 generation, const QString& path, QList<qreal> peaks) {
    if (generation != m_generation || path != m_path) {
        return; // the track changed (or the module was hidden) while the file was decoded
    }
    m_cancel.reset();
    if (peaks.isEmpty()) {
        setState(State::Failed);
        return;
    }
    remember(path, peaks);
    m_peaks = std::move(peaks);
    emit peaksChanged();
    setState(State::Ready);
}

} // namespace pulse::ui
