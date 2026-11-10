#pragma once

#include "audio/Equalizer.h"
#include "settings/EqualizerPresets.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <QtQml/qqmlregistration.h>

#include <array>
#include <optional>

class QJSEngine;
class QQmlEngine;

namespace pulse::ui {

class PlayerController;

/// QML-facing equaliser (singleton `EqualizerController`, module `Pulse.Ui`): the switches and the
/// eleven gains the user sets, sent to the audio engine as they change, and the response curve the
/// module draws.
///
/// The gains are in dB, rounded to 0.1 dB and limited to +/- `rangeDb` (12). The engine accepts
/// +/- 20 dB; the interface offers less so that the sliders stay readable.
///
/// **AUTO** (`autoPreamp`) replaces the preamp by a value computed from the bands: the loudest
/// boost of the response, negated. A sine at that frequency then comes out no louder than it went
/// in, so the equaliser alone cannot clip it. This is a protection against the obvious case, not a
/// limiter: a signal that is already near full scale can still clip on its own transients, and
/// the engine's preamp stops at -20 dB (all ten bands at +12 dB raise 21 dB). (Winamp's
/// own AUTO loads a preset per track; not done, see ADR-0023.)
///
/// **Presets** are a preamp and ten gains under a name: the built-in ones (stable ids such as
/// "rock"; the names shown are translated in QML) and the user's own, kept by a
/// `settings::UserPresetStore` handed over by the application. Applying one sets the gains and
/// switches the equaliser on (choosing a preset is a request to hear it), and leaves AUTO alone.
/// `currentBuiltInPreset` / `currentUserPreset` say which preset the gains are at the moment (both
/// empty: a custom curve).
///

/// Like `SpectrumProvider`, it is created by the application (`main`) and handed to QML through
/// `create`; it must be destroyed before the player whose engine it drives.
class EqualizerController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// The equaliser is in the signal path. Off, the sound is untouched (the gains are kept).
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    /// The preamp follows the bands (see above) instead of `preamp`.
    Q_PROPERTY(bool autoPreamp READ autoPreamp WRITE setAutoPreamp NOTIFY autoPreampChanged)
    /// The preamp set by the user, in dB. Kept (but unused) while AUTO is on.
    Q_PROPERTY(double preamp READ preamp WRITE setPreamp NOTIFY preampChanged)
    /// The preamp actually applied: `preamp`, or the automatic one.
    Q_PROPERTY(double effectivePreamp READ effectivePreamp NOTIFY effectivePreampChanged)
    /// The ten band gains, low to high, in dB.
    Q_PROPERTY(QList<double> bands READ bands NOTIFY bandsChanged)
    /// Centre frequency of each band, in Hz.
    Q_PROPERTY(QList<double> frequencies READ frequencies CONSTANT)
    /// Largest gain the interface sets, in dB (sliders run from -rangeDb to +rangeDb).
    Q_PROPERTY(double rangeDb READ rangeDb CONSTANT)
    /// The response of the ten bands (the preamp, a plain gain, is left out so that the curve
    /// passes where the sliders' handles are) as `curveSamplesPerBand` * 10 + 1 values in dB.
    /// Sample `k` sits at "column position" `k / curveSamplesPerBand - 0.5`, where the centre of
    /// band `i` is position `i`: the curve is laid out like the sliders (evenly spaced), not on a
    /// true frequency axis, so that it passes where the handles are. Position -0.5 is half a band
    /// below the first band and 9.5 half a band above the last, on the same log scale as their
    /// spacing.
    Q_PROPERTY(QList<double> curve READ curve NOTIFY curveChanged)
    Q_PROPERTY(int curveSamplesPerBand READ curveSamplesPerBand CONSTANT)
    /// Ids of the built-in presets, in display order ("flat", "rock"...).
    Q_PROPERTY(QStringList builtInPresets READ builtInPresets CONSTANT)
    /// Names of the user's presets, sorted.
    Q_PROPERTY(QStringList userPresets READ userPresets NOTIFY userPresetsChanged)
    /// Id of the built-in preset the gains are at, or "".
    Q_PROPERTY(QString currentBuiltInPreset READ currentBuiltInPreset NOTIFY currentPresetChanged)
    /// Name of the user preset the gains are at, or "".
    Q_PROPERTY(QString currentUserPreset READ currentUserPreset NOTIFY currentPresetChanged)
    /// Longest name a user preset can have (longer ones are cut).
    Q_PROPERTY(int maxPresetNameLength READ maxPresetNameLength CONSTANT)

public:
    /// Outcome of `saveUserPreset` / `checkPresetName`.
    enum PresetStatus {
        Added,       ///< a new preset (saved / would be)
        Replaced,    ///< a preset of that name exists and was (would be) overwritten
        InvalidName, ///< nothing left of the name once cleaned up
        TooMany,     ///< the limit of user presets is reached
        WriteFailed, ///< the file could not be written; nothing changed
    };
    Q_ENUM(PresetStatus)

    static constexpr double kRangeDb = 12.0;
    static constexpr int kCurveSamplesPerBand = 8;

    /// @param player must outlive this object; its engine is driven.
    explicit EqualizerController(PlayerController& player, QObject* parent = nullptr);

    /// Singleton factory used by the QML engine: returns the application instance.
    static EqualizerController* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] bool enabled() const { return m_state.enabled; }
    [[nodiscard]] bool autoPreamp() const { return m_autoPreamp; }
    [[nodiscard]] double preamp() const { return m_userPreamp; }
    [[nodiscard]] double effectivePreamp() const { return m_state.preampDb; }
    [[nodiscard]] QList<double> bands() const;
    [[nodiscard]] static QList<double> frequencies();
    [[nodiscard]] static double rangeDb() { return kRangeDb; }
    [[nodiscard]] QList<double> curve() const { return m_curve; }
    [[nodiscard]] static int curveSamplesPerBand() { return kCurveSamplesPerBand; }
    [[nodiscard]] static QStringList builtInPresets();
    [[nodiscard]] QStringList userPresets() const;
    [[nodiscard]] QString currentBuiltInPreset() const;
    [[nodiscard]] QString currentUserPreset() const;
    [[nodiscard]] static int maxPresetNameLength() {
        return settings::UserPresetStore::kMaxNameLength;
    }

    /// Where the user's presets live. Not owned; must outlive this object. Without one, the user
    /// presets are unavailable (saving fails with `WriteFailed`).
    void setPresetStore(settings::UserPresetStore* store);

    void setEnabled(bool enabled);
    void setAutoPreamp(bool enabled);
    void setPreamp(double db);

    /// Sets band @p index (0..9). Out-of-range indices and NaN are ignored; the gain is rounded
    /// to 0.1 dB and limited to the range.
    Q_INVOKABLE void setBand(int index, double db);
    /// Flat: all gains and the preamp at 0 dB. The switches (ON, AUTO) are left alone.
    Q_INVOKABLE void reset();
    /// Applies a built-in preset by id (preamp and gains), and switches the equaliser on.
    /// False when there is no such preset.
    Q_INVOKABLE bool applyBuiltInPreset(const QString& id);
    /// The same for a user preset, found by name (any case).
    Q_INVOKABLE bool applyUserPreset(const QString& name);
    /// Saves the current preamp and gains under @p name (cleaned up: see `UserPresetStore`),
    /// replacing a user preset of that name. The switches are not part of a preset.
    Q_INVOKABLE PresetStatus saveUserPreset(const QString& name);
    /// What `saveUserPreset(name)` would do, for the dialog: `Added`, `Replaced`, `InvalidName`
    /// or `TooMany`. Writes nothing.
    Q_INVOKABLE PresetStatus checkPresetName(const QString& name) const;
    /// Removes a user preset. False when there is none or the file could not be written.
    Q_INVOKABLE bool deleteUserPreset(const QString& name);
    /// Sets everything at once (start-up: one message to the engine, one notification).
    void restore(bool enabled, bool autoPreamp, double preampDb, const QList<double>& bandsDb);

    /// The loudest boost of the bands alone, in dB (0 when nothing is raised) - what AUTO takes
    /// off the preamp.
    [[nodiscard]] double peakBoostDb() const;

signals:
    void enabledChanged();
    void autoPreampChanged();
    void preampChanged();
    void effectivePreampChanged();
    void bandsChanged();
    void curveChanged();
    void userPresetsChanged();
    void currentPresetChanged();
    /// Anything the user can set changed: the signal to save the state from.
    void changed();

private:
    /// Recomputes the AUTO preamp and the curve, sends the settings to the engine, and notifies.
    /// @p bandsChanged / @p preampChanged say which user-visible properties moved.
    void apply(bool bandsDirty, bool preampDirty, bool enabledDirty, bool autoDirty);
    [[nodiscard]] int rate() const;
    [[nodiscard]] audio::EqualizerSettings bandsOnly() const;
    /// The preset (preamp and gains) the key names; keys are "builtin:<id>" and "user:<name>".
    [[nodiscard]] std::optional<settings::EqualizerPreset> presetFor(const QString& key) const;
    [[nodiscard]] settings::EqualizerPreset currentCurve() const;
    /// The key of the preset the gains are at: the one last applied or saved if it still is, else
    /// the first built-in, then user, preset that is; "" for a custom curve.
    [[nodiscard]] QString matchingPreset() const;
    void applyPresetValues(const settings::EqualizerPreset& preset, const QString& key);
    void updateCurrentPreset();

    PlayerController& m_player;
    audio::EqualizerSettings m_state; ///< what the engine was given (effective preamp)
    /// The gains as the user set them: doubles rounded to 0.1, so that 3.1 reads back as 3.1 (the
    /// engine's floats would give 3.0999999).
    std::array<double, audio::kEqualizerBands> m_bands = {};
    double m_userPreamp = 0.0;
    bool m_autoPreamp = false;
    QList<double> m_curve;
    settings::UserPresetStore* m_presets = nullptr;
    QString m_currentPreset; ///< key of `matchingPreset()` as last notified
    QString m_lastPreset;    ///< key of the preset last applied or saved
};

} // namespace pulse::ui
