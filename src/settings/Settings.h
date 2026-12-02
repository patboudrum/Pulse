#pragma once

#include "settings/WindowPlacement.h"

#include <QList>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <QtQml/qqmlregistration.h>

#include <array>
#include <memory>

class QJSEngine;
class QQmlEngine;

namespace pulse::settings {

/// Number of equaliser bands (must match `audio::kEqualizerBands`; the controller checks).
inline constexpr int kEqualizerBandCount = 10;
/// Gains are kept within +/- this many dB (the engine's own limit).
inline constexpr double kEqualizerMaxDb = 20.0;

/// What the user left the equaliser at. The preamp is the user's own setting: with `autoPreamp`
/// the controller computes another one, which is not stored.
struct EqualizerState {
    bool enabled = false;
    bool autoPreamp = false;
    double preampDb = 0.0;
    std::array<double, kEqualizerBandCount> bandsDb = {};

    friend bool operator==(const EqualizerState&, const EqualizerState&) = default;
};

/// User preferences, persisted in an INI file.
///
/// Typed, validated accessors over `QSettings`: every value read from the file is checked and
/// replaced by its default when missing or malformed (a hand-edited or corrupt file never breaks
/// the application). Each change is written to disk immediately, so a crash loses nothing.
///
/// The application owns one instance (created in `main`); QML reaches it as the singleton
/// `Settings` (`import Pulse.Settings`). Modules that need a preference receive the value (or the
/// object) from the application layer: libraries do not read the file themselves.
///
/// Values are validated for *shape* only (e.g. a language is "system" or a language tag); whether
/// a language / skin actually exists is decided by the module that uses it.
class Settings : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    /// UI language: "system" (follow the OS) or a language tag such as "en" / "fr".
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    /// Forces the opaque (non-glass) look.
    Q_PROPERTY(bool reduceTransparency READ reduceTransparency WRITE setReduceTransparency NOTIFY
                   reduceTransparencyChanged)
    /// No transitions, slides or scrolling text (ADR-0050). The audio visualization is not
    /// affected: it is the content, and View ▸ Visualization ▸ Off turns it off.
    Q_PROPERTY(bool reduceMotion READ reduceMotion WRITE setReduceMotion NOTIFY reduceMotionChanged)
    /// The sizes offered, in percent (for the menu).
    Q_PROPERTY(QList<int> interfaceScales READ interfaceScales CONSTANT)
    /// Size of the whole interface in percent (100, 125, 150, 175 or 200), on top of the
    /// desktop's own scale. Applied at the next start (`QT_SCALE_FACTOR` is read once).
    Q_PROPERTY(
        int interfaceScale READ interfaceScale WRITE setInterfaceScale NOTIFY interfaceScaleChanged)
    /// Identifier of the active skin (folder name / skin id, never a path).
    Q_PROPERTY(QString skin READ skin WRITE setSkin NOTIFY skinChanged)
    /// Audio output chosen by the user, as `AudioEngine` names it ("<backend>:<hex>"); empty means
    /// "the system default". Kept even when that device is absent at start-up, so that it is used
    /// again as soon as it is back.
    Q_PROPERTY(
        QString outputDevice READ outputDevice WRITE setOutputDevice NOTIFY outputDeviceChanged)
    /// The player's clock shows the time left instead of the time elapsed (click on the clock).
    Q_PROPERTY(bool showRemainingTime READ showRemainingTime WRITE setShowRemainingTime NOTIFY
                   showRemainingTimeChanged)

    /// What the player display shows: 0 = spectrum bars, 1 = oscilloscope, 2 = nothing (click on
    /// the display). The meaning of the numbers belongs to `SpectrumView::Mode`; here only the
    /// range is checked.
    Q_PROPERTY(
        int visualization READ visualization WRITE setVisualization NOTIFY visualizationChanged)

    /// How the window is laid out: "stacked" (the player with its modules under it), "mini" (the
    /// compact player) or "detached" (the modules in windows of their own; Windows / X11 only).
    /// Part of the saved layout (`layout/*`), with the visibility and shading of the modules below,
    /// their order and the window's own placement (`windowPlacement`). Anything else is read as
    /// "stacked".
    Q_PROPERTY(QString layoutMode READ layoutMode WRITE setLayoutMode NOTIFY layoutModeChanged)

    /// The equaliser module is shown below the player.
    Q_PROPERTY(bool equalizerVisible READ equalizerVisible WRITE setEqualizerVisible NOTIFY
                   equalizerVisibleChanged)
    /// The equaliser is "shaded": reduced to its header strip. Kept while it is hidden.
    Q_PROPERTY(bool equalizerShaded READ equalizerShaded WRITE setEqualizerShaded NOTIFY
                   equalizerShadedChanged)

    /// The playlist module is shown below the equaliser.
    Q_PROPERTY(bool playlistVisible READ playlistVisible WRITE setPlaylistVisible NOTIFY
                   playlistVisibleChanged)
    /// The playlist is "shaded": reduced to its header strip. Kept while it is hidden.
    Q_PROPERTY(bool playlistShaded READ playlistShaded WRITE setPlaylistShaded NOTIFY
                   playlistShadedChanged)

    /// The library module is shown below the playlist. Off on a fresh installation: the library
    /// is empty until the user adds a music folder.
    Q_PROPERTY(bool libraryVisible READ libraryVisible WRITE setLibraryVisible NOTIFY
                   libraryVisibleChanged)
    /// The library is "shaded": reduced to its header strip. Kept while it is hidden.
    Q_PROPERTY(
        bool libraryShaded READ libraryShaded WRITE setLibraryShaded NOTIFY libraryShadedChanged)
    /// The album-art module (the cover of the loaded track) is shown below the library. Off on a
    /// fresh installation, like the library: the stack is already tall.
    Q_PROPERTY(bool albumArtVisible READ albumArtVisible WRITE setAlbumArtVisible NOTIFY
                   albumArtVisibleChanged)
    /// The album art is "shaded": reduced to its header strip. Kept while it is hidden.
    Q_PROPERTY(bool albumArtShaded READ albumArtShaded WRITE setAlbumArtShaded NOTIFY
                   albumArtShadedChanged)
    /// The lyrics module is shown in the stack (off on a fresh installation).
    Q_PROPERTY(
        bool lyricsVisible READ lyricsVisible WRITE setLyricsVisible NOTIFY lyricsVisibleChanged)
    /// The lyrics module is "shaded": reduced to its header strip. Kept while it is hidden.
    Q_PROPERTY(bool lyricsShaded READ lyricsShaded WRITE setLyricsShaded NOTIFY lyricsShadedChanged)
    /// The Big Clock module (the playback time in large digits) is shown in the stack (off on a
    /// fresh installation).
    Q_PROPERTY(bool bigClockVisible READ bigClockVisible WRITE setBigClockVisible NOTIFY
                   bigClockVisibleChanged)
    /// The Big Clock is "shaded": reduced to its header strip. Kept while it is hidden.
    Q_PROPERTY(bool bigClockShaded READ bigClockShaded WRITE setBigClockShaded NOTIFY
                   bigClockShadedChanged)
    /// The Waveform Seeker module (the whole track as a picture, click to seek) is shown in the
    /// stack (off on a fresh installation).
    Q_PROPERTY(bool waveformVisible READ waveformVisible WRITE setWaveformVisible NOTIFY
                   waveformVisibleChanged)
    /// The Waveform Seeker is "shaded": reduced to its header strip. Kept while it is hidden.
    Q_PROPERTY(bool waveformShaded READ waveformShaded WRITE setWaveformShaded NOTIFY
                   waveformShadedChanged)
    /// The watched folders are followed while PULSE runs: a file that appears, goes or is moved
    /// is picked up by the library without a manual rescan. On by default.
    Q_PROPERTY(bool libraryWatch READ libraryWatch WRITE setLibraryWatch NOTIFY libraryWatchChanged)
    /// PULSE has an icon in the notification area (tray / StatusNotifierItem) with a small menu:
    /// play / pause, previous, next, show / hide, quit. On by default; it only exists where the
    /// desktop has a notification area (ADR-0045).
    Q_PROPERTY(bool trayIcon READ trayIcon WRITE setTrayIcon NOTIFY trayIconChanged)
    /// Closing the window hides it into the notification area and the music goes on, instead of
    /// quitting. Only in force while the icon is there (`trayIcon` and a notification area):
    /// without one the close button still quits. **Off by default** (ADR-0045).
    Q_PROPERTY(bool closeToTray READ closeToTray WRITE setCloseToTray NOTIFY closeToTrayChanged)
    /// A desktop notification (title, artist, cover) when the track changes while PULSE is not the
    /// window the user is looking at. **Off by default**: a program that talks over the desktop
    /// unasked is a surprise (ADR-0048).
    Q_PROPERTY(bool trackNotifications READ trackNotifications WRITE setTrackNotifications NOTIFY
                   trackNotificationsChanged)
    /// The lyrics of a track that has none of its own may be looked up online (LRCLIB): its title,
    /// artist, album and length are sent. **Off by default**; only the user turns it on, in
    /// Options ▸ Online lookup, after reading what is sent (ADR-0043).
    Q_PROPERTY(bool onlineLyrics READ onlineLyrics WRITE setOnlineLyrics NOTIFY onlineLyricsChanged)
    /// The cover of a track that has none may be looked up online (MusicBrainz, Cover Art Archive):
    /// its album and artist are sent. **Off by default**, like `onlineLyrics`.
    Q_PROPERTY(bool onlineCovers READ onlineCovers WRITE setOnlineCovers NOTIFY onlineCoversChanged)

    /// Top-to-bottom order of the stacked modules under the player, by id ("equalizer",
    /// "playlist", "library", "albumart", "lyrics", "bigclock", "waveform"). Always holds every
    /// known module exactly once: unknown or repeated ids are dropped and the missing ones are
    /// appended in the default order.
    Q_PROPERTY(
        QStringList moduleOrder READ moduleOrder WRITE setModuleOrder NOTIFY moduleOrderChanged)

    /// Play the playlist in random order, and what happens at its end: 0 = stop, 1 = start over,
    /// 2 = repeat the track. The numbers are `PlayerController::RepeatMode`'s; here only the range
    /// is checked.
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY shuffleChanged)
    Q_PROPERTY(int repeat READ repeat WRITE setRepeat NOTIFY repeatChanged)

    /// Volume knob position, 0..1 (see `PlayerController::volume`; the knob is not the raw gain).
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    /// Stereo balance, -1 (left) .. +1 (right).
    Q_PROPERTY(double balance READ balance WRITE setBalance NOTIFY balanceChanged)

public:
    /// What a fresh installation starts with: loud enough to hear, not at full blast.
    static constexpr double kDefaultVolume = 0.8;
    /// Number of visualization modes (bars, oscilloscope, off).
    static constexpr int kVisualizationModes = 3;
    /// Number of repeat modes (off, all, one).
    static constexpr int kRepeatModes = 3;

    /// The stacked modules in their default order (top to bottom).
    static QStringList defaultModuleOrder();
    /// @p order made into a valid one (every known module once; see `moduleOrder`).
    static QStringList sanitizedModuleOrder(const QStringList& order);
    /// The layout modes, default first: "stacked", "mini", "detached".
    static QStringList layoutModes();
    /// The windows whose placement is remembered: the layout modes (the main window), then the
    /// modules ("equalizer", "playlist", "library", "albumart", "lyrics", "bigclock", "waveform")
    /// that have a window of their own in the detached mode.
    static QStringList placementKeys();

    /// @param filePath INI file to read and write (created on the first change).
    explicit Settings(const QString& filePath, QObject* parent = nullptr);
    ~Settings() override;

    /// Singleton factory used by the QML engine: returns the application instance.
    static Settings* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    /// Per-user location of the preferences file (`~/.config/PULSE/pulse.ini` on Linux,
    /// `%APPDATA%\PULSE\pulse.ini` on Windows).
    [[nodiscard]] static QString defaultFilePath();

    /// True if @p id is a well-formed skin identifier (letters, digits, `.`, `_`, `-`; no path
    /// separators, so it can never escape the skins directory).
    [[nodiscard]] static bool isValidSkinId(const QString& id);

    /// The sizes of the interface offered (percent).
    static constexpr std::array<int, 5> kInterfaceScales{100, 125, 150, 175, 200};
    /// True if @p percent is one of `kInterfaceScales`.
    [[nodiscard]] static bool isValidInterfaceScale(int percent);
    /// The interface size saved in the preferences file at @p path (100 if there is none or it is
    /// not valid). Reads the file only and never writes: `main` needs the answer before the
    /// application object exists, so before `Settings` can.
    [[nodiscard]] static int savedInterfaceScale(const QString& path);
    /// True if @p id is empty (system default) or shaped like an output device id: a lower-case
    /// backend tag, a colon and hexadecimal digits.
    [[nodiscard]] static bool isValidOutputDeviceId(const QString& id);

    [[nodiscard]] QString filePath() const;

    [[nodiscard]] QString language() const;
    void setLanguage(const QString& language);

    [[nodiscard]] bool reduceTransparency() const;
    void setReduceTransparency(bool reduce);

    [[nodiscard]] bool reduceMotion() const;
    void setReduceMotion(bool reduce);

    [[nodiscard]] QList<int> interfaceScales() const;
    [[nodiscard]] int interfaceScale() const;
    void setInterfaceScale(int percent);

    [[nodiscard]] QString skin() const;
    void setSkin(const QString& skin);

    [[nodiscard]] QString outputDevice() const;
    void setOutputDevice(const QString& id);

    [[nodiscard]] bool showRemainingTime() const;
    void setShowRemainingTime(bool remaining);

    [[nodiscard]] int visualization() const;
    /// Out-of-range values are refused.
    void setVisualization(int mode);

    /// Out-of-range values are clamped (and NaN refused), so the stored value is always usable.
    /// Unlike the other preferences these two change dozens of times a second while a slider is
    /// dragged: they are written to disk once the changes stop (a fraction of a second), or at
    /// destruction, instead of on every step.
    [[nodiscard]] double volume() const;
    void setVolume(double volume);
    [[nodiscard]] double balance() const;
    void setBalance(double balance);

    [[nodiscard]] bool shuffle() const;
    void setShuffle(bool enabled);
    [[nodiscard]] int repeat() const;
    /// Out-of-range values are refused.
    void setRepeat(int mode);

    [[nodiscard]] bool equalizerVisible() const;
    void setEqualizerVisible(bool visible);

    [[nodiscard]] bool equalizerShaded() const;
    void setEqualizerShaded(bool shaded);

    [[nodiscard]] bool playlistVisible() const;
    void setPlaylistVisible(bool visible);
    [[nodiscard]] bool playlistShaded() const;
    void setPlaylistShaded(bool shaded);
    [[nodiscard]] bool libraryVisible() const;
    void setLibraryVisible(bool visible);
    [[nodiscard]] bool libraryShaded() const;
    void setLibraryShaded(bool shaded);
    [[nodiscard]] bool libraryWatch() const;
    void setLibraryWatch(bool watch);
    [[nodiscard]] bool trayIcon() const;
    void setTrayIcon(bool shown);
    [[nodiscard]] bool closeToTray() const;
    void setCloseToTray(bool close);
    [[nodiscard]] bool trackNotifications() const;
    void setTrackNotifications(bool notify);
    [[nodiscard]] bool albumArtVisible() const;
    void setAlbumArtVisible(bool visible);
    [[nodiscard]] bool albumArtShaded() const;
    void setAlbumArtShaded(bool shaded);
    [[nodiscard]] bool onlineLyrics() const;
    void setOnlineLyrics(bool online);
    [[nodiscard]] bool onlineCovers() const;
    void setOnlineCovers(bool online);
    [[nodiscard]] bool lyricsVisible() const;
    void setLyricsVisible(bool visible);
    [[nodiscard]] bool lyricsShaded() const;
    void setLyricsShaded(bool shaded);
    [[nodiscard]] bool bigClockVisible() const;
    void setBigClockVisible(bool visible);
    [[nodiscard]] bool bigClockShaded() const;
    void setBigClockShaded(bool shaded);
    [[nodiscard]] bool waveformVisible() const;
    void setWaveformVisible(bool visible);
    [[nodiscard]] bool waveformShaded() const;
    void setWaveformShaded(bool shaded);
    [[nodiscard]] QStringList moduleOrder() const;
    void setModuleOrder(const QStringList& order);

    [[nodiscard]] QString layoutMode() const;
    /// An unknown mode is refused.
    void setLayoutMode(const QString& mode);

    /// Where the window was left in layout mode @p mode (see `placementKeys`): each mode remembers
    /// its own size and position, and so does each module window of the detached mode. Not a QML
    /// property (`WindowMemory` and `WindowGroup` own the live windows). A placement that cannot be
    /// used (absurd numbers, unknown key) reads as "never saved".
    [[nodiscard]] WindowPlacement windowPlacement(const QString& mode) const;
    void setWindowPlacement(const QString& mode, const WindowPlacement& placement);

    /// The equaliser's switches and gains. Not a QML property (the equaliser controller owns the
    /// live values); `main` restores it at start-up and saves it on every change. Gains are clamped
    /// to +/- `kEqualizerMaxDb` and NaN becomes 0. Written like the volume: once a drag settles.
    [[nodiscard]] EqualizerState equalizer() const;
    void setEqualizer(const EqualizerState& state);

    /// Writes any pending deferred change now (volume / balance / equaliser).
    void flush();

signals:
    void languageChanged();
    void reduceTransparencyChanged();
    void reduceMotionChanged();
    void interfaceScaleChanged();
    void skinChanged();
    void outputDeviceChanged();
    void showRemainingTimeChanged();
    void visualizationChanged();
    void equalizerVisibleChanged();
    void equalizerShadedChanged();
    void playlistVisibleChanged();
    void playlistShadedChanged();
    void libraryVisibleChanged();
    void libraryShadedChanged();
    void libraryWatchChanged();
    void trayIconChanged();
    void closeToTrayChanged();
    void trackNotificationsChanged();
    void onlineLyricsChanged();
    void onlineCoversChanged();
    void albumArtVisibleChanged();
    void albumArtShadedChanged();
    void lyricsVisibleChanged();
    void lyricsShadedChanged();
    void bigClockVisibleChanged();
    void bigClockShadedChanged();
    void waveformVisibleChanged();
    void waveformShadedChanged();
    void moduleOrderChanged();
    void layoutModeChanged();
    void shuffleChanged();
    void repeatChanged();
    /// Raised by `setEqualizer` (not by a load).
    void equalizerChanged();
    void volumeChanged();
    void balanceChanged();

private:
    void load();
    void store(const QString& key, const QVariant& value);
    /// Writes what was set on the store to disk, reporting (once) a failure.
    void syncStore();

    std::unique_ptr<QSettings> m_store;
    QString m_language;
    bool m_reduceTransparency = false;
    bool m_reduceMotion = false;
    int m_interfaceScale = 100;
    QString m_skin;
    QString m_outputDevice; ///< empty = system default
    bool m_showRemainingTime = false;
    int m_visualization = 0;
    double m_volume = kDefaultVolume;
    double m_balance = 0.0;
    bool m_equalizerVisible = true;
    bool m_equalizerShaded = false;
    bool m_playlistVisible = true;
    bool m_playlistShaded = false;
    bool m_libraryVisible = false;
    bool m_libraryShaded = false;
    bool m_libraryWatch = true;
    bool m_trayIcon = true;
    bool m_closeToTray = false;
    bool m_trackNotifications = false;
    bool m_onlineLyrics = false;
    bool m_onlineCovers = false;
    bool m_albumArtVisible = false;
    bool m_albumArtShaded = false;
    bool m_lyricsVisible = false;
    bool m_lyricsShaded = false;
    bool m_bigClockVisible = false;
    bool m_bigClockShaded = false;
    bool m_waveformVisible = false;
    bool m_waveformShaded = false;
    QStringList m_moduleOrder = defaultModuleOrder();
    QString m_layoutMode;
    bool m_shuffle = false;
    int m_repeat = 0;
    EqualizerState m_equalizer;
    bool m_equalizerDirty = false;
    bool m_volumeDirty = false; ///< changed, not yet written
    bool m_balanceDirty = false;
    QTimer m_flushTimer; ///< single shot: coalesces the deferred writes
    bool m_writeFailureReported = false;
};

} // namespace pulse::settings
