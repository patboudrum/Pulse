#pragma once

#include "audio/SpectrumService.h"

#include <QList>
#include <QObject>
#include <QTimer>

#include <QtQml/qqmlregistration.h>

#include <cstdint>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

class PlayerController;

/// QML-facing spectrum feed (singleton `Spectrum`, module `Pulse.Ui`): the bar levels and the
/// waveform of what is being played, refreshed at ~60 Hz while there is something to show.
///
/// The FFT runs on the audio module's own analysis thread (`audio::SpectrumService`); this object
/// only copies the latest result once per display frame. Nothing runs — no thread wake-up, no
/// timer, no tap in the audio callback — unless a display asked for it (`enabled`) and the sound
/// is playing or the bars are still falling. That is what keeps a hidden or minimised window at
/// ~0 % CPU: the view sets `enabled` from its visibility.
///
/// Like `PlayerController`, it is created by the application (`main`) and handed to QML through
/// `create`; it must be destroyed before the controller (it reads the controller's engine).
class SpectrumProvider : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Spectrum)
    QML_SINGLETON

    /// A view needs the data. Set it while a spectrum / oscilloscope is visible, clear it when not.
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    /// True while the analysis is actually running (enabled, and playing or still decaying).
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    /// Bar levels, 0..1, `bandCount` of them, low frequencies first. All zeros at rest.
    Q_PROPERTY(QList<qreal> bands READ bands NOTIFY frameChanged)
    /// Waveform of the last few milliseconds, -1..1, mono, oldest first (empty until the first
    /// frame).
    Q_PROPERTY(QList<qreal> waveform READ waveform NOTIFY frameChanged)

    // Presentation. Skins will set these (bar count, range, smoothing); they are not persisted.
    /// Number of bars, 1..256.
    Q_PROPERTY(int bandCount READ bandCount WRITE setBandCount NOTIFY configChanged)
    /// FFT length (power of two, 256..16384; other values are rounded): longer = finer, slower.
    Q_PROPERTY(int fftSize READ fftSize WRITE setFftSize NOTIFY configChanged)
    /// How slowly a bar falls, 0 (instant) .. 0.99 (very slow).
    Q_PROPERTY(double smoothing READ smoothing WRITE setSmoothing NOTIFY configChanged)
    /// Frequency range covered by the bars, in Hz.
    Q_PROPERTY(double minFrequency READ minFrequency WRITE setMinFrequency NOTIFY configChanged)
    Q_PROPERTY(double maxFrequency READ maxFrequency WRITE setMaxFrequency NOTIFY configChanged)

public:
    /// @param player must outlive this object; its engine is analysed.
    explicit SpectrumProvider(PlayerController& player, QObject* parent = nullptr);
    ~SpectrumProvider() override;

    /// Singleton factory used by the QML engine: returns the application instance.
    static SpectrumProvider* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] bool enabled() const { return m_enabled; }
    [[nodiscard]] bool running() const { return m_running; }
    [[nodiscard]] QList<qreal> bands() const { return m_bands; }
    [[nodiscard]] QList<qreal> waveform() const { return m_waveform; }
    [[nodiscard]] int bandCount() const;
    [[nodiscard]] int fftSize() const;
    [[nodiscard]] double smoothing() const;
    [[nodiscard]] double minFrequency() const;
    [[nodiscard]] double maxFrequency() const;

    void setEnabled(bool enabled);
    void setBandCount(int count);
    void setFftSize(int size);
    void setSmoothing(double smoothing);
    void setMinFrequency(double hertz);
    void setMaxFrequency(double hertz);

signals:
    void enabledChanged();
    void runningChanged();
    /// A new frame arrived: `bands` and `waveform` changed.
    void frameChanged();
    void configChanged();

private:
    void poll();
    /// Starts or stops the analysis and the timer according to `enabled`, the play state and
    /// whether the bars are still moving.
    void updateActivity();
    void updateConfig(const audio::SpectrumConfig& config);
    /// Replaces the published bars by silence (a view that is shown again starts from rest).
    void clearFrame();

    PlayerController& m_player;
    audio::SpectrumService m_service;
    QTimer m_timer;
    bool m_enabled = false;
    bool m_running = false;
    bool m_atRest = true; ///< the last frame had every bar at zero
    std::uint64_t m_sequence = 0;
    QList<qreal> m_bands;
    QList<qreal> m_waveform;
};

} // namespace pulse::ui
