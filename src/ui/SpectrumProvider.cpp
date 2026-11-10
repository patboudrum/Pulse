#include "ui/SpectrumProvider.h"

#include "ui/PlayerController.h"

#include <QJSEngine>
#include <QQmlEngine>

#include <algorithm>

namespace pulse::ui {

namespace {

SpectrumProvider* g_instance = nullptr;

/// Display refresh (~60 Hz).
constexpr int kFrameIntervalMs = 16;

} // namespace

SpectrumProvider::SpectrumProvider(PlayerController& player, QObject* parent)
    : QObject(parent), m_player(player), m_service(player.engine()) {
    g_instance = this;
    m_timer.setInterval(kFrameIntervalMs);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &SpectrumProvider::poll);
    connect(&m_player, &PlayerController::stateChanged, this, &SpectrumProvider::updateActivity);
    clearFrame();
}

SpectrumProvider::~SpectrumProvider() {
    if (g_instance == this) {
        g_instance = nullptr;
    }
}

SpectrumProvider* SpectrumProvider::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        // The application owns the instance: the engine must not delete it.
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

void SpectrumProvider::setEnabled(bool enabled) {
    if (enabled == m_enabled) {
        return;
    }
    m_enabled = enabled;
    emit enabledChanged();
    updateActivity();
}

void SpectrumProvider::updateActivity() {
    const bool want = m_enabled && (m_player.state() == PlayerController::Playing || !m_atRest);
    if (want == m_running) {
        return;
    }
    m_running = want;
    m_service.setActive(want);
    if (want) {
        m_timer.start();
    } else {
        m_timer.stop();
        if (!m_atRest) {
            clearFrame(); // disabled while bars were up: a view shown later starts from rest
        }
    }
    emit runningChanged();
}

void SpectrumProvider::poll() {
    audio::SpectrumFrame frame;
    if (!m_service.latest(frame, m_sequence)) {
        return;
    }
    m_sequence = frame.sequence;
    m_bands.assign(frame.bands.begin(), frame.bands.end());
    m_waveform.assign(frame.waveform.begin(), frame.waveform.end());
    m_atRest =
        std::all_of(frame.bands.begin(), frame.bands.end(), [](float v) { return v <= 0.0F; });
    emit frameChanged();
    if (m_atRest) {
        updateActivity(); // the bars have fallen to rest after the sound stopped: switch off
    }
}

void SpectrumProvider::clearFrame() {
    const auto count = static_cast<qsizetype>(m_service.config().bandCount);
    m_bands = QList<qreal>(count, 0.0);
    m_waveform.clear();
    m_atRest = true;
    emit frameChanged();
}

int SpectrumProvider::bandCount() const {
    return m_service.config().bandCount;
}
int SpectrumProvider::fftSize() const {
    return m_service.config().fftSize;
}
double SpectrumProvider::smoothing() const {
    return static_cast<double>(m_service.config().smoothing);
}
double SpectrumProvider::minFrequency() const {
    return static_cast<double>(m_service.config().minFrequency);
}
double SpectrumProvider::maxFrequency() const {
    return static_cast<double>(m_service.config().maxFrequency);
}

void SpectrumProvider::updateConfig(const audio::SpectrumConfig& config) {
    const audio::SpectrumConfig before = m_service.config();
    m_service.setConfig(config);
    if (m_service.config() == before) {
        return;
    }
    if (m_service.config().bandCount != before.bandCount && m_atRest) {
        clearFrame(); // keep `bands` the right length even while nothing is playing
    }
    emit configChanged();
}

void SpectrumProvider::setBandCount(int count) {
    audio::SpectrumConfig config = m_service.config();
    config.bandCount = count;
    updateConfig(config);
}
void SpectrumProvider::setFftSize(int size) {
    audio::SpectrumConfig config = m_service.config();
    config.fftSize = size;
    updateConfig(config);
}
void SpectrumProvider::setSmoothing(double smoothing) {
    audio::SpectrumConfig config = m_service.config();
    config.smoothing = static_cast<float>(smoothing);
    updateConfig(config);
}
void SpectrumProvider::setMinFrequency(double hertz) {
    audio::SpectrumConfig config = m_service.config();
    config.minFrequency = static_cast<float>(hertz);
    updateConfig(config);
}
void SpectrumProvider::setMaxFrequency(double hertz) {
    audio::SpectrumConfig config = m_service.config();
    config.maxFrequency = static_cast<float>(hertz);
    updateConfig(config);
}

} // namespace pulse::ui
