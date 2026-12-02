#include "settings/Settings.h"

#include "core/PortableMode.h"

#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QVariant>

#include <algorithm>
#include <cmath>
#include <optional>

namespace pulse::settings {

namespace {

const QString kSystemLanguage = QStringLiteral("system");
const QString kDefaultSkin = QStringLiteral("pulse-glass-dark");

const QString kKeySchemaVersion = QStringLiteral("schemaVersion");
// Note: the INI section "general" is special for QSettings (it is the root group), so avoid it.
const QString kKeyLanguage = QStringLiteral("interface/language");
const QString kKeyReduceTransparency = QStringLiteral("appearance/reduceTransparency");
const QString kKeyReduceMotion = QStringLiteral("appearance/reduceMotion");
const QString kKeyInterfaceScale = QStringLiteral("appearance/interfaceScale");
const QString kKeySkin = QStringLiteral("appearance/skin");
const QString kKeyOutputDevice = QStringLiteral("audio/outputDevice");
const QString kKeyShowRemainingTime = QStringLiteral("display/showRemainingTime");
const QString kKeyVisualization = QStringLiteral("display/visualization");
const QString kKeyVolume = QStringLiteral("audio/volume");
const QString kKeyBalance = QStringLiteral("audio/balance");
// The saved layout. The module flags used to live with each module (phases 4.2 - 6.1): the old keys
// are still read when the new one is absent, and removed when the new one is first written.
const QString kKeyEqualizerVisible = QStringLiteral("layout/equalizerVisible");
const QString kKeyEqualizerShaded = QStringLiteral("layout/equalizerShaded");
const QString kKeyPlaylistVisible = QStringLiteral("layout/playlistVisible");
const QString kKeyPlaylistShaded = QStringLiteral("layout/playlistShaded");
const QString kKeyLibraryVisible = QStringLiteral("layout/libraryVisible");
const QString kKeyLibraryShaded = QStringLiteral("layout/libraryShaded");
const QString kKeyLibraryWatch = QStringLiteral("library/watch");
const QString kKeyTrayIcon = QStringLiteral("tray/icon");
const QString kKeyCloseToTray = QStringLiteral("tray/closeToTray");
const QString kKeyTrackNotifications = QStringLiteral("notifications/trackChange");
const QString kKeyOnlineLyrics = QStringLiteral("online/lyrics");
const QString kKeyOnlineCovers = QStringLiteral("online/covers");
const QString kKeyAlbumArtVisible = QStringLiteral("layout/albumArtVisible");
const QString kKeyAlbumArtShaded = QStringLiteral("layout/albumArtShaded");
const QString kKeyLyricsVisible = QStringLiteral("layout/lyricsVisible");
const QString kKeyLyricsShaded = QStringLiteral("layout/lyricsShaded");
const QString kKeyBigClockVisible = QStringLiteral("layout/bigClockVisible");
const QString kKeyBigClockShaded = QStringLiteral("layout/bigClockShaded");
const QString kKeyWaveformVisible = QStringLiteral("layout/waveformVisible");
const QString kKeyWaveformShaded = QStringLiteral("layout/waveformShaded");
const QString kOldKeyEqualizerVisible = QStringLiteral("equalizer/visible");
const QString kOldKeyEqualizerShaded = QStringLiteral("equalizer/shaded");
const QString kOldKeyPlaylistVisible = QStringLiteral("playlist/visible");
const QString kOldKeyPlaylistShaded = QStringLiteral("playlist/shaded");
const QString kKeyModuleOrder = QStringLiteral("layout/moduleOrder");
const QString kKeyLayoutMode = QStringLiteral("layout/mode");
const QString kModeStacked = QStringLiteral("stacked");
const QString kModeMini = QStringLiteral("mini");
const QString kModeDetached = QStringLiteral("detached");
/// Keys of the window placement of a layout mode: section `[window_<mode>]`.
QString windowKey(const QString& mode, const char* field) {
    return QStringLiteral("window_%1/%2").arg(mode, QString::fromLatin1(field));
}
/// Screen names are short ("DP-1", "\\.\DISPLAY1"); anything longer or multi-line is not one.
constexpr int kMaxScreenNameLength = 256;
/// Window coordinates and sizes beyond this are a corrupt file, not a desktop.
constexpr int kMaxWindowCoordinate = 100000;
const QString kKeyShuffle = QStringLiteral("playlist/shuffle");
const QString kKeyRepeat = QStringLiteral("playlist/repeat");
const QString kKeyEqualizerEnabled = QStringLiteral("equalizer/enabled");
const QString kKeyEqualizerAuto = QStringLiteral("equalizer/auto");
const QString kKeyEqualizerPreamp = QStringLiteral("equalizer/preamp");
/// Band `n` is stored as "equalizer/band<n>" (one key each: readable and editable by hand).
QString equalizerBandKey(int band) {
    return QStringLiteral("equalizer/band%1").arg(band);
}

/// How long after the last volume / balance change the file is written.
constexpr int kDeferredWriteMs = 400;

/// Bumped when a key changes meaning, so that a later version can migrate older files.
constexpr int kSchemaVersion = 1;

Settings* g_instance = nullptr;

/// "system" or a language tag ("fr", "fr-ca", "pt_BR"), lower-cased. Empty means "system".
/// Returns nothing when the text is not shaped like a language tag.
std::optional<QString> sanitizeLanguage(const QString& raw) {
    const QString value = raw.trimmed().toLower();
    if (value.isEmpty()) {
        return kSystemLanguage;
    }
    static const QRegularExpression pattern(
        QStringLiteral("^(system|[a-z]{2,3}([-_][a-z0-9]{2,8})*)$"));
    if (!pattern.match(value).hasMatch()) {
        return std::nullopt;
    }
    return value;
}

/// QSettings returns booleans as "true"/"false" text (INI); QVariant::toBool() would turn any
/// other non-empty text into true, so parse strictly and fall back otherwise.
bool parseBool(const QVariant& value, bool fallback) {
    if (value.metaType().id() == QMetaType::Bool) {
        return value.toBool();
    }
    const QString text = value.toString().trimmed().toLower();
    if (text == QLatin1String("true") || text == QLatin1String("1")) {
        return true;
    }
    if (text == QLatin1String("false") || text == QLatin1String("0")) {
        return false;
    }
    return fallback;
}

/// A finite number read from the file, clamped to [@p low, @p high]; @p fallback for anything else
/// (missing, text, NaN, infinity).
double parseNumber(const QVariant& value, double low, double high, double fallback) {
    bool ok = false;
    const double number = value.toString().trimmed().toDouble(&ok);
    if (!ok || !std::isfinite(number)) {
        return fallback;
    }
    return std::clamp(number, low, high);
}

/// A gain within the engine's limits; NaN and infinities become 0.
double sanitizeGain(double db) {
    return std::isfinite(db) ? std::clamp(db, -kEqualizerMaxDb, kEqualizerMaxDb) : 0.0;
}

EqualizerState sanitized(EqualizerState state) {
    state.preampDb = sanitizeGain(state.preampDb);
    for (double& band : state.bandsDb) {
        band = sanitizeGain(band);
    }
    return state;
}

} // namespace

Settings::Settings(const QString& filePath, QObject* parent)
    : QObject(parent), m_store(std::make_unique<QSettings>(filePath, QSettings::IniFormat)),
      m_language(kSystemLanguage), m_skin(kDefaultSkin), m_layoutMode(kModeStacked) {
    if (g_instance == nullptr) {
        g_instance = this;
    }
    m_flushTimer.setSingleShot(true);
    m_flushTimer.setInterval(kDeferredWriteMs);
    connect(&m_flushTimer, &QTimer::timeout, this, &Settings::flush);
    load();
}

Settings::~Settings() {
    flush();
    if (g_instance == this) {
        g_instance = nullptr;
    }
}

Settings* Settings::create(QQmlEngine* /*qmlEngine*/, QJSEngine* /*jsEngine*/) {
    if (g_instance != nullptr) {
        // The application owns the instance: the engine must not delete it.
        QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    }
    return g_instance;
}

QString Settings::defaultFilePath() {
    // A portable copy keeps its preferences next to the executable (ADR-0051).
    if (const std::string portable = core::portableDataDirUtf8(); !portable.empty()) {
        return QString::fromStdString(portable) + QStringLiteral("/pulse.ini");
    }
    // Constructing a QSettings does not touch the disk: only used to obtain the platform path.
    return QSettings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("PULSE"),
                     QStringLiteral("pulse"))
        .fileName();
}

bool Settings::isValidSkinId(const QString& id) {
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$"));
    return pattern.match(id).hasMatch();
}

bool Settings::isValidInterfaceScale(int percent) {
    return std::ranges::find(kInterfaceScales, percent) != kInterfaceScales.end();
}

int Settings::savedInterfaceScale(const QString& path) {
    if (!QFileInfo::exists(path)) {
        return 100;
    }
    const QSettings file(path, QSettings::IniFormat);
    bool ok = false;
    const int percent = file.value(kKeyInterfaceScale).toString().toInt(&ok);
    return ok && isValidInterfaceScale(percent) ? percent : 100;
}

bool Settings::isValidOutputDeviceId(const QString& id) {
    static const QRegularExpression pattern(QStringLiteral("^([a-z0-9]{1,16}:[0-9a-f]{0,1024})?$"));
    return pattern.match(id).hasMatch();
}

void Settings::load() {
    (void)m_store->allKeys(); // forces the file to be parsed so that its status is meaningful

    if (m_store->status() == QSettings::FormatError) {
        // QSettings refuses to overwrite a file it cannot parse, which would silently disable
        // saving forever: keep the bad file for inspection and start again from a fresh one.
        const QString path = m_store->fileName();
        const QString backup = path + QStringLiteral(".bad");
        QFile::remove(backup);
        if (QFile::rename(path, backup)) {
            qWarning() << "Settings:" << path << "is corrupt, moved to" << backup
                       << "- using the default preferences";
            m_store = std::make_unique<QSettings>(path, QSettings::IniFormat);
        } else {
            qWarning() << "Settings:" << path << "is corrupt and cannot be moved aside";
        }
        return;
    }
    if (m_store->status() != QSettings::NoError) {
        qWarning() << "Settings: cannot read" << m_store->fileName()
                   << "- using the default preferences";
        return;
    }

    const QVariant language = m_store->value(kKeyLanguage);
    if (language.isValid()) {
        if (const auto clean = sanitizeLanguage(language.toString())) {
            m_language = *clean;
        } else {
            qWarning() << "Settings: ignoring invalid language" << language.toString();
        }
    }

    m_reduceTransparency = parseBool(m_store->value(kKeyReduceTransparency), m_reduceTransparency);

    m_reduceMotion = parseBool(m_store->value(kKeyReduceMotion), m_reduceMotion);

    const QVariant scale = m_store->value(kKeyInterfaceScale);
    if (scale.isValid()) {
        bool scaleOk = false;
        const int percent = scale.toString().toInt(&scaleOk);
        if (scaleOk && isValidInterfaceScale(percent)) {
            m_interfaceScale = percent;
        } else {
            qWarning() << "Settings: ignoring invalid interface size" << scale.toString();
        }
    }

    const QString skin = m_store->value(kKeySkin).toString().trimmed();
    if (!skin.isEmpty()) {
        if (isValidSkinId(skin)) {
            m_skin = skin;
        } else {
            qWarning() << "Settings: ignoring invalid skin id" << skin;
        }
    }

    m_showRemainingTime = parseBool(m_store->value(kKeyShowRemainingTime), m_showRemainingTime);

    bool visualizationOk = false;
    const int visualization = m_store->value(kKeyVisualization).toString().toInt(&visualizationOk);
    if (visualizationOk && visualization >= 0 && visualization < kVisualizationModes) {
        m_visualization = visualization;
    }

    m_volume = parseNumber(m_store->value(kKeyVolume), 0.0, 1.0, m_volume);
    m_balance = parseNumber(m_store->value(kKeyBalance), -1.0, 1.0, m_balance);

    const auto layoutFlag = [this](const QString& key, const QString& oldKey, bool fallback) {
        return parseBool(m_store->contains(key) ? m_store->value(key) : m_store->value(oldKey),
                         fallback);
    };
    m_equalizerVisible =
        layoutFlag(kKeyEqualizerVisible, kOldKeyEqualizerVisible, m_equalizerVisible);
    m_equalizerShaded = layoutFlag(kKeyEqualizerShaded, kOldKeyEqualizerShaded, m_equalizerShaded);
    m_playlistVisible = layoutFlag(kKeyPlaylistVisible, kOldKeyPlaylistVisible, m_playlistVisible);
    m_playlistShaded = layoutFlag(kKeyPlaylistShaded, kOldKeyPlaylistShaded, m_playlistShaded);
    m_libraryVisible = parseBool(m_store->value(kKeyLibraryVisible), m_libraryVisible);
    m_libraryShaded = parseBool(m_store->value(kKeyLibraryShaded), m_libraryShaded);
    m_libraryWatch = parseBool(m_store->value(kKeyLibraryWatch), m_libraryWatch);
    m_trayIcon = parseBool(m_store->value(kKeyTrayIcon), m_trayIcon);
    m_closeToTray = parseBool(m_store->value(kKeyCloseToTray), m_closeToTray);
    m_trackNotifications = parseBool(m_store->value(kKeyTrackNotifications), m_trackNotifications);
    m_onlineLyrics = parseBool(m_store->value(kKeyOnlineLyrics), m_onlineLyrics);
    m_onlineCovers = parseBool(m_store->value(kKeyOnlineCovers), m_onlineCovers);
    m_albumArtVisible = parseBool(m_store->value(kKeyAlbumArtVisible), m_albumArtVisible);
    m_albumArtShaded = parseBool(m_store->value(kKeyAlbumArtShaded), m_albumArtShaded);
    m_lyricsVisible = parseBool(m_store->value(kKeyLyricsVisible), m_lyricsVisible);
    m_lyricsShaded = parseBool(m_store->value(kKeyLyricsShaded), m_lyricsShaded);
    m_bigClockVisible = parseBool(m_store->value(kKeyBigClockVisible), m_bigClockVisible);
    m_bigClockShaded = parseBool(m_store->value(kKeyBigClockShaded), m_bigClockShaded);
    m_waveformVisible = parseBool(m_store->value(kKeyWaveformVisible), m_waveformVisible);
    m_waveformShaded = parseBool(m_store->value(kKeyWaveformShaded), m_waveformShaded);
    if (const QString mode = m_store->value(kKeyLayoutMode).toString().trimmed().toLower();
        layoutModes().contains(mode)) {
        m_layoutMode = mode;
    }
    m_moduleOrder = sanitizedModuleOrder(m_store->value(kKeyModuleOrder).toStringList());
    m_shuffle = parseBool(m_store->value(kKeyShuffle), m_shuffle);
    bool repeatOk = false;
    const int repeat = m_store->value(kKeyRepeat).toString().toInt(&repeatOk);
    if (repeatOk && repeat >= 0 && repeat < kRepeatModes) {
        m_repeat = repeat;
    }
    m_equalizer.enabled = parseBool(m_store->value(kKeyEqualizerEnabled), m_equalizer.enabled);
    m_equalizer.autoPreamp = parseBool(m_store->value(kKeyEqualizerAuto), m_equalizer.autoPreamp);
    m_equalizer.preampDb = parseNumber(m_store->value(kKeyEqualizerPreamp), -kEqualizerMaxDb,
                                       kEqualizerMaxDb, m_equalizer.preampDb);
    for (int band = 0; band < kEqualizerBandCount; ++band) {
        auto& gain = m_equalizer.bandsDb[static_cast<std::size_t>(band)];
        gain = parseNumber(m_store->value(equalizerBandKey(band)), -kEqualizerMaxDb,
                           kEqualizerMaxDb, gain);
    }

    const QString device = m_store->value(kKeyOutputDevice).toString().trimmed();
    if (isValidOutputDeviceId(device)) {
        m_outputDevice = device;
    } else {
        qWarning() << "Settings: ignoring invalid output device id";
    }
}

void Settings::store(const QString& key, const QVariant& value) {
    m_store->setValue(kKeySchemaVersion, kSchemaVersion);
    m_store->setValue(key, value);
    syncStore();
}

void Settings::syncStore() {
    m_store->sync(); // written immediately: a crash must not lose the preference

    if (m_store->status() != QSettings::NoError && !m_writeFailureReported) {
        m_writeFailureReported = true; // do not flood the log on every change
        qWarning() << "Settings: cannot write" << m_store->fileName()
                   << "- preferences will not be saved";
    }
}

QString Settings::filePath() const {
    return m_store->fileName();
}

QString Settings::language() const {
    return m_language;
}

void Settings::setLanguage(const QString& language) {
    const auto clean = sanitizeLanguage(language);
    if (!clean) {
        qWarning() << "Settings: invalid language" << language;
        return;
    }
    if (*clean == m_language) {
        return;
    }
    m_language = *clean;
    store(kKeyLanguage, m_language);
    emit languageChanged();
}

bool Settings::reduceTransparency() const {
    return m_reduceTransparency;
}

void Settings::setReduceTransparency(bool reduce) {
    if (reduce == m_reduceTransparency) {
        return;
    }
    m_reduceTransparency = reduce;
    store(kKeyReduceTransparency, m_reduceTransparency);
    emit reduceTransparencyChanged();
}

bool Settings::reduceMotion() const {
    return m_reduceMotion;
}

void Settings::setReduceMotion(bool reduce) {
    if (reduce == m_reduceMotion) {
        return;
    }
    m_reduceMotion = reduce;
    store(kKeyReduceMotion, m_reduceMotion);
    emit reduceMotionChanged();
}

QList<int> Settings::interfaceScales() const {
    return {kInterfaceScales.begin(), kInterfaceScales.end()};
}

int Settings::interfaceScale() const {
    return m_interfaceScale;
}

void Settings::setInterfaceScale(int percent) {
    if (!isValidInterfaceScale(percent)) {
        qWarning() << "Settings: ignoring invalid interface size" << percent;
        return;
    }
    if (percent == m_interfaceScale) {
        return;
    }
    m_interfaceScale = percent;
    store(kKeyInterfaceScale, m_interfaceScale);
    emit interfaceScaleChanged();
}

QString Settings::skin() const {
    return m_skin;
}

void Settings::setSkin(const QString& skin) {
    const QString clean = skin.trimmed();
    if (!isValidSkinId(clean)) {
        qWarning() << "Settings: invalid skin id" << skin;
        return;
    }
    if (clean == m_skin) {
        return;
    }
    m_skin = clean;
    store(kKeySkin, m_skin);
    emit skinChanged();
}

QString Settings::outputDevice() const {
    return m_outputDevice;
}

void Settings::setOutputDevice(const QString& id) {
    const QString clean = id.trimmed();
    if (!isValidOutputDeviceId(clean)) {
        qWarning() << "Settings: invalid output device id";
        return;
    }
    if (clean == m_outputDevice) {
        return;
    }
    m_outputDevice = clean;
    store(kKeyOutputDevice, m_outputDevice);
    emit outputDeviceChanged();
}

bool Settings::showRemainingTime() const {
    return m_showRemainingTime;
}

void Settings::setShowRemainingTime(bool remaining) {
    if (remaining == m_showRemainingTime) {
        return;
    }
    m_showRemainingTime = remaining;
    store(kKeyShowRemainingTime, m_showRemainingTime);
    emit showRemainingTimeChanged();
}

int Settings::visualization() const {
    return m_visualization;
}

void Settings::setVisualization(int mode) {
    if (mode < 0 || mode >= kVisualizationModes) {
        qWarning() << "Settings: invalid visualization mode" << mode;
        return;
    }
    if (mode == m_visualization) {
        return;
    }
    m_visualization = mode;
    store(kKeyVisualization, m_visualization);
    emit visualizationChanged();
}

bool Settings::playlistVisible() const {
    return m_playlistVisible;
}

void Settings::setPlaylistVisible(bool visible) {
    if (visible == m_playlistVisible) {
        return;
    }
    m_playlistVisible = visible;
    m_store->remove(kOldKeyPlaylistVisible);
    store(kKeyPlaylistVisible, m_playlistVisible);
    emit playlistVisibleChanged();
}

bool Settings::playlistShaded() const {
    return m_playlistShaded;
}

void Settings::setPlaylistShaded(bool shaded) {
    if (shaded == m_playlistShaded) {
        return;
    }
    m_playlistShaded = shaded;
    m_store->remove(kOldKeyPlaylistShaded);
    store(kKeyPlaylistShaded, m_playlistShaded);
    emit playlistShadedChanged();
}

bool Settings::shuffle() const {
    return m_shuffle;
}

void Settings::setShuffle(bool enabled) {
    if (enabled == m_shuffle) {
        return;
    }
    m_shuffle = enabled;
    store(kKeyShuffle, m_shuffle);
    emit shuffleChanged();
}

int Settings::repeat() const {
    return m_repeat;
}

void Settings::setRepeat(int mode) {
    if (mode < 0 || mode >= kRepeatModes) {
        qWarning() << "Settings: invalid repeat mode" << mode;
        return;
    }
    if (mode == m_repeat) {
        return;
    }
    m_repeat = mode;
    store(kKeyRepeat, m_repeat);
    emit repeatChanged();
}

QStringList Settings::defaultModuleOrder() {
    return {QStringLiteral("equalizer"), QStringLiteral("playlist"), QStringLiteral("library"),
            QStringLiteral("albumart"),  QStringLiteral("lyrics"),   QStringLiteral("bigclock"),
            QStringLiteral("waveform")};
}

QStringList Settings::sanitizedModuleOrder(const QStringList& order) {
    const QStringList known = defaultModuleOrder();
    QStringList result;
    for (const QString& id : order) {
        if (known.contains(id) && !result.contains(id)) {
            result.append(id);
        }
    }
    for (const QString& id : known) {
        if (!result.contains(id)) {
            result.append(id);
        }
    }
    return result;
}

bool Settings::libraryVisible() const {
    return m_libraryVisible;
}

void Settings::setLibraryVisible(bool visible) {
    if (visible == m_libraryVisible) {
        return;
    }
    m_libraryVisible = visible;
    store(kKeyLibraryVisible, m_libraryVisible);
    emit libraryVisibleChanged();
}

bool Settings::libraryShaded() const {
    return m_libraryShaded;
}

void Settings::setLibraryShaded(bool shaded) {
    if (shaded == m_libraryShaded) {
        return;
    }
    m_libraryShaded = shaded;
    store(kKeyLibraryShaded, m_libraryShaded);
    emit libraryShadedChanged();
}

bool Settings::libraryWatch() const {
    return m_libraryWatch;
}

void Settings::setLibraryWatch(bool watch) {
    if (watch == m_libraryWatch) {
        return;
    }
    m_libraryWatch = watch;
    store(kKeyLibraryWatch, m_libraryWatch);
    emit libraryWatchChanged();
}

bool Settings::trayIcon() const {
    return m_trayIcon;
}

void Settings::setTrayIcon(bool shown) {
    if (shown == m_trayIcon) {
        return;
    }
    m_trayIcon = shown;
    store(kKeyTrayIcon, m_trayIcon);
    emit trayIconChanged();
}

bool Settings::closeToTray() const {
    return m_closeToTray;
}

void Settings::setCloseToTray(bool close) {
    if (close == m_closeToTray) {
        return;
    }
    m_closeToTray = close;
    store(kKeyCloseToTray, m_closeToTray);
    emit closeToTrayChanged();
}

bool Settings::trackNotifications() const {
    return m_trackNotifications;
}

void Settings::setTrackNotifications(bool notify) {
    if (notify == m_trackNotifications) {
        return;
    }
    m_trackNotifications = notify;
    store(kKeyTrackNotifications, m_trackNotifications);
    emit trackNotificationsChanged();
}

bool Settings::onlineLyrics() const {
    return m_onlineLyrics;
}

void Settings::setOnlineLyrics(bool online) {
    if (online == m_onlineLyrics) {
        return;
    }
    m_onlineLyrics = online;
    store(kKeyOnlineLyrics, m_onlineLyrics);
    emit onlineLyricsChanged();
}

bool Settings::onlineCovers() const {
    return m_onlineCovers;
}

void Settings::setOnlineCovers(bool online) {
    if (online == m_onlineCovers) {
        return;
    }
    m_onlineCovers = online;
    store(kKeyOnlineCovers, m_onlineCovers);
    emit onlineCoversChanged();
}

bool Settings::albumArtVisible() const {
    return m_albumArtVisible;
}

void Settings::setAlbumArtVisible(bool visible) {
    if (visible == m_albumArtVisible) {
        return;
    }
    m_albumArtVisible = visible;
    store(kKeyAlbumArtVisible, m_albumArtVisible);
    emit albumArtVisibleChanged();
}

bool Settings::albumArtShaded() const {
    return m_albumArtShaded;
}

void Settings::setAlbumArtShaded(bool shaded) {
    if (shaded == m_albumArtShaded) {
        return;
    }
    m_albumArtShaded = shaded;
    store(kKeyAlbumArtShaded, m_albumArtShaded);
    emit albumArtShadedChanged();
}

bool Settings::lyricsVisible() const {
    return m_lyricsVisible;
}

void Settings::setLyricsVisible(bool visible) {
    if (visible == m_lyricsVisible) {
        return;
    }
    m_lyricsVisible = visible;
    store(kKeyLyricsVisible, m_lyricsVisible);
    emit lyricsVisibleChanged();
}

bool Settings::lyricsShaded() const {
    return m_lyricsShaded;
}

void Settings::setLyricsShaded(bool shaded) {
    if (shaded == m_lyricsShaded) {
        return;
    }
    m_lyricsShaded = shaded;
    store(kKeyLyricsShaded, m_lyricsShaded);
    emit lyricsShadedChanged();
}

bool Settings::bigClockVisible() const {
    return m_bigClockVisible;
}

void Settings::setBigClockVisible(bool visible) {
    if (visible == m_bigClockVisible) {
        return;
    }
    m_bigClockVisible = visible;
    store(kKeyBigClockVisible, m_bigClockVisible);
    emit bigClockVisibleChanged();
}

bool Settings::bigClockShaded() const {
    return m_bigClockShaded;
}

void Settings::setBigClockShaded(bool shaded) {
    if (shaded == m_bigClockShaded) {
        return;
    }
    m_bigClockShaded = shaded;
    store(kKeyBigClockShaded, m_bigClockShaded);
    emit bigClockShadedChanged();
}

bool Settings::waveformVisible() const {
    return m_waveformVisible;
}

void Settings::setWaveformVisible(bool visible) {
    if (visible == m_waveformVisible) {
        return;
    }
    m_waveformVisible = visible;
    store(kKeyWaveformVisible, m_waveformVisible);
    emit waveformVisibleChanged();
}

bool Settings::waveformShaded() const {
    return m_waveformShaded;
}

void Settings::setWaveformShaded(bool shaded) {
    if (shaded == m_waveformShaded) {
        return;
    }
    m_waveformShaded = shaded;
    store(kKeyWaveformShaded, m_waveformShaded);
    emit waveformShadedChanged();
}

QStringList Settings::moduleOrder() const {
    return m_moduleOrder;
}

void Settings::setModuleOrder(const QStringList& order) {
    const QStringList clean = sanitizedModuleOrder(order);
    if (clean == m_moduleOrder) {
        return;
    }
    m_moduleOrder = clean;
    store(kKeyModuleOrder, m_moduleOrder);
    emit moduleOrderChanged();
}

QStringList Settings::layoutModes() {
    return {kModeStacked, kModeMini, kModeDetached};
}

QStringList Settings::placementKeys() {
    // The main window in each layout mode, and the modules that get a window of their own in the
    // detached mode (named after the module, like `moduleOrder`).
    return layoutModes() + defaultModuleOrder();
}

QString Settings::layoutMode() const {
    return m_layoutMode;
}

void Settings::setLayoutMode(const QString& mode) {
    const QString clean = mode.trimmed().toLower();
    if (!layoutModes().contains(clean)) {
        qWarning() << "Settings: unknown layout mode" << mode;
        return;
    }
    if (clean == m_layoutMode) {
        return;
    }
    m_layoutMode = clean;
    store(kKeyLayoutMode, m_layoutMode);
    emit layoutModeChanged();
}

WindowPlacement Settings::windowPlacement(const QString& mode) const {
    WindowPlacement placement;
    if (!placementKeys().contains(mode)) {
        return placement;
    }
    const auto number = [this, &mode](const char* field, int minimum, int maximum) {
        bool ok = false;
        const int value = m_store->value(windowKey(mode, field)).toString().toInt(&ok);
        return ok && value >= minimum && value <= maximum ? std::optional<int>(value)
                                                          : std::nullopt;
    };
    const auto width = number("width", 1, kMaxWindowCoordinate);
    const auto height = number("height", 1, kMaxWindowCoordinate);
    if (width && height) {
        placement.size = QSize(*width, *height);
    }
    const QString screen = m_store->value(windowKey(mode, "screen")).toString().trimmed();
    if (screen.size() <= kMaxScreenNameLength && !screen.contains(QLatin1Char('\n'))) {
        placement.screen = screen;
    }
    const auto x = number("x", -kMaxWindowCoordinate, kMaxWindowCoordinate);
    const auto y = number("y", -kMaxWindowCoordinate, kMaxWindowCoordinate);
    if (x && y) {
        placement.offset = QPoint(*x, *y);
    }
    return placement;
}

void Settings::setWindowPlacement(const QString& mode, const WindowPlacement& placement) {
    if (!placementKeys().contains(mode)) {
        qWarning() << "Settings: unknown window" << mode;
        return;
    }
    if (placement == windowPlacement(mode) || !placement.size.isValid()) {
        return;
    }
    // A key per number, in one write: readable and editable by hand.
    m_store->setValue(windowKey(mode, "width"), placement.size.width());
    m_store->setValue(windowKey(mode, "height"), placement.size.height());
    m_store->setValue(windowKey(mode, "screen"), placement.screen);
    if (placement.offset) {
        m_store->setValue(windowKey(mode, "x"), placement.offset->x());
        m_store->setValue(windowKey(mode, "y"), placement.offset->y());
    } else {
        m_store->remove(windowKey(mode, "x"));
        m_store->remove(windowKey(mode, "y"));
    }
    m_store->setValue(kKeySchemaVersion, kSchemaVersion);
    syncStore();
}

bool Settings::equalizerShaded() const {
    return m_equalizerShaded;
}

void Settings::setEqualizerShaded(bool shaded) {
    if (shaded == m_equalizerShaded) {
        return;
    }
    m_equalizerShaded = shaded;
    m_store->remove(kOldKeyEqualizerShaded);
    store(kKeyEqualizerShaded, m_equalizerShaded);
    emit equalizerShadedChanged();
}

bool Settings::equalizerVisible() const {
    return m_equalizerVisible;
}

void Settings::setEqualizerVisible(bool visible) {
    if (visible == m_equalizerVisible) {
        return;
    }
    m_equalizerVisible = visible;
    m_store->remove(kOldKeyEqualizerVisible);
    store(kKeyEqualizerVisible, m_equalizerVisible);
    emit equalizerVisibleChanged();
}

EqualizerState Settings::equalizer() const {
    return m_equalizer;
}

void Settings::setEqualizer(const EqualizerState& state) {
    const EqualizerState clean = sanitized(state);
    if (clean == m_equalizer) {
        return;
    }
    m_equalizer = clean;
    m_equalizerDirty = true;
    m_flushTimer.start(); // a slider drag changes it dozens of times a second
    emit equalizerChanged();
}

double Settings::volume() const {
    return m_volume;
}

void Settings::setVolume(double volume) {
    if (std::isnan(volume)) {
        qWarning() << "Settings: ignoring invalid volume";
        return;
    }
    const double clean = std::clamp(volume, 0.0, 1.0);
    if (clean == m_volume) {
        return;
    }
    m_volume = clean;
    m_volumeDirty = true;
    m_flushTimer.start(); // restarts: one write after the last change
    emit volumeChanged();
}

double Settings::balance() const {
    return m_balance;
}

void Settings::setBalance(double balance) {
    if (std::isnan(balance)) {
        qWarning() << "Settings: ignoring invalid balance";
        return;
    }
    const double clean = std::clamp(balance, -1.0, 1.0);
    if (clean == m_balance) {
        return;
    }
    m_balance = clean;
    m_balanceDirty = true;
    m_flushTimer.start();
    emit balanceChanged();
}

void Settings::flush() {
    m_flushTimer.stop();
    // The values only reach QSettings here: it would otherwise sync on its own after each
    // `setValue`, which is exactly what the deferral avoids.
    if (m_volumeDirty) {
        m_volumeDirty = false;
        store(kKeyVolume, m_volume);
    }
    if (m_balanceDirty) {
        m_balanceDirty = false;
        store(kKeyBalance, m_balance);
    }
    if (m_equalizerDirty) {
        m_equalizerDirty = false;
        // Thirteen values, one write to disk.
        m_store->setValue(kKeySchemaVersion, kSchemaVersion);
        m_store->setValue(kKeyEqualizerEnabled, m_equalizer.enabled);
        m_store->setValue(kKeyEqualizerAuto, m_equalizer.autoPreamp);
        m_store->setValue(kKeyEqualizerPreamp, m_equalizer.preampDb);
        for (int band = 0; band < kEqualizerBandCount; ++band) {
            m_store->setValue(equalizerBandKey(band),
                              m_equalizer.bandsDb[static_cast<std::size_t>(band)]);
        }
        syncStore();
    }
}

} // namespace pulse::settings
