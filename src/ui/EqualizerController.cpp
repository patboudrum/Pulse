#include "ui/EqualizerController.h"

#include "ui/PlayerController.h"

#include <QJSEngine>
#include <QQmlEngine>

#include <algorithm>
#include <cmath>

namespace pulse::ui {

namespace {

EqualizerController* g_instance = nullptr;

/// Used when no output is open (the rate only shifts the curve of the top bands very slightly).
constexpr int kFallbackRate = 48000;
/// Resolution of the search for the loudest boost, log-spaced over the audible range.
constexpr int kPeakSteps = 400;

double rounded(double db) {
    return std::round(db * 10.0) / 10.0;
}

double limited(double db) {
    return std::clamp(rounded(db), -EqualizerController::kRangeDb, EqualizerController::kRangeDb);
}

const QString kBuiltInPrefix = QStringLiteral("builtin:");
const QString kUserPrefix = QStringLiteral("user:");

/// True if the preset's gains, as the interface would set them, equal @p curve.
bool sameCurve(const settings::EqualizerPreset& preset, const settings::EqualizerPreset& curve) {
    if (limited(preset.preampDb) != curve.preampDb) {
        return false;
    }
    for (std::size_t i = 0; i < preset.bandsDb.size(); ++i) {
        if (limited(preset.bandsDb[i]) != curve.bandsDb[i]) {
            return false;
        }
    }
    return true;
}

} // namespace

EqualizerController::EqualizerController(PlayerController& player, QObject* parent)
    : QObject(parent), m_player(player) {
    if (g_instance == nullptr) {
        g_instance = this;
    }
    apply(false, false, false, false);
}

EqualizerController* EqualizerController::create(QQmlEngine* /*qmlEngine*/,
                                                 QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        // The application owns the instance: the engine must not delete it.
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

QList<double> EqualizerController::bands() const {
    return {m_bands.begin(), m_bands.end()};
}

QList<double> EqualizerController::frequencies() {
    return {audio::kEqualizerCentresHz.begin(), audio::kEqualizerCentresHz.end()};
}

int EqualizerController::rate() const {
    const int rate = m_player.engine().sampleRate();
    return rate > 0 ? rate : kFallbackRate;
}

audio::EqualizerSettings EqualizerController::bandsOnly() const {
    audio::EqualizerSettings settings = m_state;
    settings.enabled = true;
    settings.preampDb = 0.0F;
    return settings;
}

double EqualizerController::peakBoostDb() const {
    const audio::EqualizerSettings settings = bandsOnly();
    const int sampleRate = rate();
    // Nothing above the Nyquist frequency; the engine also leaves out bands near it.
    const double top = std::min(20000.0, 0.45 * sampleRate);
    double peak = 0.0;
    for (int i = 0; i <= kPeakSteps; ++i) {
        const double hz = 20.0 * std::pow(top / 20.0, static_cast<double>(i) / kPeakSteps);
        peak = std::max(peak, audio::Equalizer::responseDb(settings, hz, sampleRate));
    }
    return peak;
}

QStringList EqualizerController::builtInPresets() {
    QStringList ids;
    for (const settings::BuiltInPreset& entry : settings::builtInEqualizerPresets()) {
        ids.append(QString::fromLatin1(entry.id));
    }
    return ids;
}

QStringList EqualizerController::userPresets() const {
    return m_presets != nullptr ? m_presets->names() : QStringList();
}

QString EqualizerController::currentBuiltInPreset() const {
    return m_currentPreset.startsWith(kBuiltInPrefix) ? m_currentPreset.mid(kBuiltInPrefix.size())
                                                      : QString();
}

QString EqualizerController::currentUserPreset() const {
    return m_currentPreset.startsWith(kUserPrefix) ? m_currentPreset.mid(kUserPrefix.size())
                                                   : QString();
}

void EqualizerController::setPresetStore(settings::UserPresetStore* store) {
    m_presets = store;
    emit userPresetsChanged();
    updateCurrentPreset();
}

std::optional<settings::EqualizerPreset> EqualizerController::presetFor(const QString& key) const {
    if (key.startsWith(kBuiltInPrefix)) {
        return settings::builtInEqualizerPreset(key.mid(kBuiltInPrefix.size()));
    }
    if (key.startsWith(kUserPrefix) && m_presets != nullptr) {
        return m_presets->preset(key.mid(kUserPrefix.size()));
    }
    return std::nullopt;
}

settings::EqualizerPreset EqualizerController::currentCurve() const {
    settings::EqualizerPreset curve;
    curve.preampDb = m_userPreamp;
    curve.bandsDb = m_bands;
    return curve;
}

QString EqualizerController::matchingPreset() const {
    const settings::EqualizerPreset curve = currentCurve();
    if (!m_lastPreset.isEmpty()) {
        const auto last = presetFor(m_lastPreset);
        if (last && sameCurve(*last, curve)) {
            return m_lastPreset;
        }
    }
    for (const settings::BuiltInPreset& entry : settings::builtInEqualizerPresets()) {
        if (sameCurve(entry.preset, curve)) {
            return kBuiltInPrefix + QString::fromLatin1(entry.id);
        }
    }
    if (m_presets != nullptr) {
        for (const QString& name : m_presets->names()) {
            const auto preset = m_presets->preset(name);
            if (preset && sameCurve(*preset, curve)) {
                return kUserPrefix + name;
            }
        }
    }
    return {};
}

void EqualizerController::updateCurrentPreset() {
    const QString now = matchingPreset();
    if (now != m_currentPreset) {
        m_currentPreset = now;
        emit currentPresetChanged();
    }
}

void EqualizerController::applyPresetValues(const settings::EqualizerPreset& preset,
                                            const QString& key) {
    bool bandsDirty = false;
    for (std::size_t i = 0; i < m_bands.size(); ++i) {
        const double gain = limited(preset.bandsDb[i]);
        if (gain != m_bands[i]) {
            m_bands[i] = gain;
            bandsDirty = true;
        }
    }
    const double preamp = limited(preset.preampDb);
    const bool preampDirty = preamp != m_userPreamp;
    m_userPreamp = preamp;
    // Choosing a preset is asking to hear it.
    const bool enabledDirty = !m_state.enabled;
    m_state.enabled = true;
    m_lastPreset = key;
    apply(bandsDirty, preampDirty, enabledDirty, false);
}

bool EqualizerController::applyBuiltInPreset(const QString& id) {
    const auto preset = settings::builtInEqualizerPreset(id);
    if (!preset) {
        return false;
    }
    applyPresetValues(*preset, kBuiltInPrefix + id);
    return true;
}

bool EqualizerController::applyUserPreset(const QString& name) {
    if (m_presets == nullptr) {
        return false;
    }
    const QString stored = m_presets->findName(name);
    const auto preset = m_presets->preset(stored);
    if (stored.isEmpty() || !preset) {
        return false;
    }
    applyPresetValues(*preset, kUserPrefix + stored);
    return true;
}

EqualizerController::PresetStatus EqualizerController::checkPresetName(const QString& name) const {
    if (settings::UserPresetStore::cleanName(name).isEmpty()) {
        return PresetStatus::InvalidName;
    }
    if (m_presets == nullptr) {
        return PresetStatus::WriteFailed;
    }
    if (!m_presets->findName(name).isEmpty()) {
        return PresetStatus::Replaced;
    }
    return m_presets->names().size() >= settings::UserPresetStore::kMaxPresets
               ? PresetStatus::TooMany
               : PresetStatus::Added;
}

EqualizerController::PresetStatus EqualizerController::saveUserPreset(const QString& name) {
    if (m_presets == nullptr) {
        return PresetStatus::WriteFailed;
    }
    // A preset of the same name in other letters is replaced under the new spelling.
    const QString clean = settings::UserPresetStore::cleanName(name);
    const QString previous = m_presets->findName(clean);
    switch (m_presets->save(clean, currentCurve())) {
    case settings::UserPresetStore::SaveResult::InvalidName:
        return PresetStatus::InvalidName;
    case settings::UserPresetStore::SaveResult::TooMany:
        return PresetStatus::TooMany;
    case settings::UserPresetStore::SaveResult::WriteFailed:
        return PresetStatus::WriteFailed;
    case settings::UserPresetStore::SaveResult::Added:
    case settings::UserPresetStore::SaveResult::Replaced:
        break;
    }
    m_lastPreset = kUserPrefix + clean;
    emit userPresetsChanged();
    updateCurrentPreset();
    return previous.isEmpty() ? PresetStatus::Added : PresetStatus::Replaced;
}

bool EqualizerController::deleteUserPreset(const QString& name) {
    if (m_presets == nullptr || !m_presets->remove(name)) {
        return false;
    }
    emit userPresetsChanged();
    updateCurrentPreset();
    return true;
}

void EqualizerController::setEnabled(bool enabled) {
    if (enabled == m_state.enabled) {
        return;
    }
    m_state.enabled = enabled;
    apply(false, false, true, false);
}

void EqualizerController::setAutoPreamp(bool enabled) {
    if (enabled == m_autoPreamp) {
        return;
    }
    m_autoPreamp = enabled;
    apply(false, false, false, true);
}

void EqualizerController::setPreamp(double db) {
    if (std::isnan(db)) {
        return;
    }
    const double clean = limited(db);
    if (clean == m_userPreamp) {
        return;
    }
    m_userPreamp = clean;
    apply(false, true, false, false);
}

void EqualizerController::setBand(int index, double db) {
    if (index < 0 || index >= audio::kEqualizerBands || std::isnan(db)) {
        return;
    }
    const double clean = limited(db);
    auto& gain = m_bands[static_cast<std::size_t>(index)];
    if (clean == gain) {
        return;
    }
    gain = clean;
    apply(true, false, false, false);
}

void EqualizerController::reset() {
    const bool bandsMoved =
        std::any_of(m_bands.begin(), m_bands.end(), [](double gain) { return gain != 0.0; });
    const bool preampMoved = m_userPreamp != 0.0;
    if (!bandsMoved && !preampMoved) {
        return;
    }
    m_bands.fill(0.0);
    m_userPreamp = 0.0;
    apply(bandsMoved, preampMoved, false, false);
}

void EqualizerController::restore(bool enabled, bool autoPreamp, double preampDb,
                                  const QList<double>& bandsDb) {
    m_state.enabled = enabled;
    m_autoPreamp = autoPreamp;
    m_userPreamp = std::isnan(preampDb) ? 0.0 : limited(preampDb);
    for (qsizetype i = 0; i < audio::kEqualizerBands; ++i) {
        const double value = i < bandsDb.size() ? bandsDb[i] : 0.0;
        m_bands[static_cast<std::size_t>(i)] = std::isnan(value) ? 0.0 : limited(value);
    }
    apply(true, true, true, true);
}

void EqualizerController::apply(bool bandsDirty, bool preampDirty, bool enabledDirty,
                                bool autoDirty) {
    const auto oldEffective = static_cast<double>(m_state.preampDb);

    // What the engine will use. The peak is measured with the preamp out of the way.
    for (std::size_t i = 0; i < m_bands.size(); ++i) {
        m_state.bandsDb[i] = static_cast<float>(m_bands[i]);
    }
    m_state.preampDb = static_cast<float>(
        m_autoPreamp ? -std::min(peakBoostDb(), static_cast<double>(audio::kEqualizerMaxDb))
                     : m_userPreamp);
    m_player.engine().setEqualizer(m_state);

    // The curve is the shape the bands give, without the preamp: it passes where the handles are,
    // whatever the preamp (a plain gain, shown by its own slider) is doing.
    const audio::EqualizerSettings settings = bandsOnly();
    const int sampleRate = rate();
    const int count = audio::kEqualizerBands * kCurveSamplesPerBand + 1;
    QList<double> curve;
    curve.reserve(count);
    const auto& centres = audio::kEqualizerCentresHz;
    for (int k = 0; k < count; ++k) {
        // Position along the sliders; the segment it lies in sets the log-frequency step.
        const double position = static_cast<double>(k) / kCurveSamplesPerBand - 0.5;
        const int segment =
            std::clamp(static_cast<int>(std::floor(position)), 0, audio::kEqualizerBands - 2);
        const auto lower = static_cast<double>(centres[static_cast<std::size_t>(segment)]);
        const auto upper = static_cast<double>(centres[static_cast<std::size_t>(segment) + 1]);
        const double hz = lower * std::pow(upper / lower, position - segment);
        curve.append(
            audio::Equalizer::responseDb(settings, std::min(hz, 0.45 * sampleRate), sampleRate));
    }
    m_curve = std::move(curve);

    if (enabledDirty) {
        emit enabledChanged();
    }
    if (autoDirty) {
        emit autoPreampChanged();
    }
    if (bandsDirty) {
        emit bandsChanged();
    }
    if (preampDirty) {
        emit preampChanged();
    }
    if (static_cast<double>(m_state.preampDb) != oldEffective || preampDirty || autoDirty) {
        emit effectivePreampChanged();
    }
    emit curveChanged();
    updateCurrentPreset();
    if (bandsDirty || preampDirty || enabledDirty || autoDirty) {
        emit changed();
    }
}

} // namespace pulse::ui
