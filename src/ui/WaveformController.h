#pragma once

#include <QList>
#include <QString>
#include <QThreadPool>

#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <deque>
#include <memory>
#include <utility>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

class PlayerController;

/// The waveform of the loaded track, for the Waveform Seeker module (singleton `Waveform`, module
/// `Pulse.Ui`).
///
/// It follows the player: when the loaded track changes the file is decoded from end to end on a
/// thread of its own (`audio::analyzeWaveform`) and `peaks` — the loudness along the track, 0..1,
/// at most 2000 values — is filled in when that is done. Nothing is decoded until a view says it is
/// looking (`enabled`: the module is shown): a hidden module costs nothing, and hiding it gives up
/// an analysis that is running. A track that changes while it is being analysed makes the answer
/// stale: it is thrown away, and the job is told to stop.
///
/// The last few waveforms are kept in memory (by file path), so going back to a track, or hiding
/// and showing the module, costs nothing. Nothing is written to disk.
///
/// `state` says where it stands: "idle" (no track, or nobody is looking), "analysing", "ready",
/// "failed" (the file cannot be decoded, or is longer than four hours).
///
/// Like `PlayerController`, it is created by the application and handed to QML through `create`.
class WaveformController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Waveform)
    QML_SINGLETON

    /// A view is showing the waveform: it is computed. Off, nothing is decoded.
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    /// "idle", "analysing", "ready" or "failed".
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    /// The loudness along the loaded track (empty unless `state` is "ready").
    Q_PROPERTY(QList<qreal> peaks READ peaks NOTIFY peaksChanged)

public:
    explicit WaveformController(PlayerController& player, QObject* parent = nullptr);
    ~WaveformController() override;

    /// How many waveforms are kept.
    static constexpr int kCacheSize = 8;

    /// Singleton factory used by the QML engine: returns the application instance.
    static WaveformController* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    [[nodiscard]] QString state() const;
    [[nodiscard]] QList<qreal> peaks() const { return m_peaks; }

    /// Decodes the loaded track again, forgetting what was kept for it.
    Q_INVOKABLE void reload();

signals:
    void enabledChanged();
    void stateChanged();
    void peaksChanged();

private:
    enum class State { Idle, Analysing, Ready, Failed };

    void onMediaChanged();
    /// Starts the analysis of the loaded track when a view wants it and it is not there yet.
    void lookUp();
    /// Forgets what is shown and gives up the analysis in flight.
    void clear();
    void adopt(quint64 generation, const QString& path, QList<qreal> peaks);
    void setState(State state);
    [[nodiscard]] const QList<qreal>* cached(const QString& path) const;
    void remember(const QString& path, const QList<qreal>& peaks);

    PlayerController& m_player;
    bool m_enabled = false;
    State m_state = State::Idle;
    QList<qreal> m_peaks;
    // The file being shown (or analysed), which answer is current, and the stop flag of the job in
    // flight.
    QString m_path;
    quint64 m_generation = 0;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    std::deque<std::pair<QString, QList<qreal>>> m_cache; ///< newest last
    // Last member: its job ends before anything it posts to goes away.
    QThreadPool m_pool;
};

} // namespace pulse::ui
