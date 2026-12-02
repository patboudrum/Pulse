#include "audio/AudioEngine.h"
#include "core/AppInfo.h"
#include "core/PortableMode.h"
#include "cover/CoverStore.h"
#include "library/LibraryDatabase.h"
#include "online/OnlineCache.h"
#include "online/OnlineClient.h"
#include "platform/MediaSession.h"
#include "platform/SingleInstance.h"
#include "playlist/MediaFiles.h"
#include "settings/EqualizerPresets.h"
#include "settings/Settings.h"
#include "skins/SkinLoader.h"
#include "ui/CoverImageProvider.h"
#include "ui/EqualizerController.h"
#include "ui/Fonts.h"
#include "ui/IconProvider.h"
#include "ui/LanguageManager.h"
#include "ui/LaunchHandler.h"
#include "ui/LibraryController.h"
#include "ui/LyricsController.h"
#include "ui/MediaSessionController.h"
#include "ui/OnlineCoverController.h"
#include "ui/PlayerController.h"
#include "ui/PlaylistModel.h"
#include "ui/PlaylistPersistence.h"
#include "ui/SkinManager.h"
#include "ui/SpectrumProvider.h"
#include "ui/Theme.h"
#include "ui/TrackNotifier.h"
#include "ui/TrayController.h"
#include "ui/WaveformController.h"
#include "ui/WindowGroup.h"
#include "ui/WindowMemory.h"
#if defined(Q_OS_WIN)
#include "platform/windows/AppUserModelId.h"
#endif
#if defined(PULSE_PLATFORM_MPRIS)
#include "platform/linux/DesktopNotifier.h"
#include "platform/linux/MprisService.h"
#elif defined(PULSE_PLATFORM_SMTC)
#include "platform/SmtcSession.h"
#include "platform/windows/WinrtSmtcBackend.h"
#endif

#include <QByteArray>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QList>
#include <QQmlApplicationEngine>
#include <QString>
#include <QThreadPool>
#include <QUrl>
#include <QWindow>
#include <QtGlobal>

#include <algorithm>
#include <memory>
#include <string>

int main(int argc, char* argv[]) {
#ifdef Q_OS_LINUX
    // A pure Qt Quick application gets Qt's basic QML file dialog from the KDE platform theme (no
    // Ctrl / Shift multi-selection). The portal theme opens the desktop's own file chooser instead
    // (KDE, GNOME…) and falls back to the QML one if no portal runs. It only affects dialogs and
    // system settings: the window itself is drawn by our own theme. Must precede QGuiApplication;
    // the user's own QT_QPA_PLATFORMTHEME still wins.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORMTHEME")) {
        qputenv("QT_QPA_PLATFORMTHEME", "xdgdesktopportal");
    }
#endif
    // The size of the interface (Options ▸ Interface size) is Qt's scale factor, which is read once
    // as the application object is made: the saved choice is read from the file before it. An
    // explicit QT_SCALE_FACTOR of the user wins.
    if (!qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) {
        const int percent = pulse::settings::Settings::savedInterfaceScale(
            pulse::settings::Settings::defaultFilePath());
        if (percent != 100) {
            qputenv("QT_SCALE_FACTOR", QByteArray::number(percent / 100.0, 'f', 2));
        }
    }
#ifdef Q_OS_WIN
    // The identity Windows groups the taskbar button by and names the media controls after; the
    // installer's shortcut carries the same one (ADR-0051). Before any window exists.
    pulse::platform::setAppUserModelId(QString::fromUtf8(
        pulse::core::appId().data(), static_cast<qsizetype>(pulse::core::appId().size())));
#endif
    QGuiApplication app(argc, argv);

    // A portable copy (a marker next to the executable) keeps its data in a folder next to it; the
    // modules that write there create their own sub-folders, this one is made if it is missing.
    if (const std::string portable = pulse::core::portableDataDirUtf8(); !portable.empty()) {
        QDir().mkpath(QString::fromStdString(portable));
    }

    const auto name = QString::fromUtf8(pulse::core::appName().data(),
                                        static_cast<qsizetype>(pulse::core::appName().size()));
    const auto version = QString::fromUtf8(
        pulse::core::appVersion().data(), static_cast<qsizetype>(pulse::core::appVersion().size()));
    QGuiApplication::setApplicationName(name);
    QGuiApplication::setApplicationVersion(version);
    // The name of the application's `.desktop` file: how the desktop pairs the window (Wayland's
    // app id) and the media controls with the icon and the name (ADR-0048).
    const auto appId = QString::fromUtf8(pulse::core::appId().data(),
                                         static_cast<qsizetype>(pulse::core::appId().size()));
    QGuiApplication::setDesktopFileName(appId);
    // Inter and JetBrains Mono, named by the theme tokens, ship with the application.
    pulse::ui::registerBundledFonts();

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("PULSE media player"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("files"),
                                 QStringLiteral("Audio files or folders to play."),
                                 QStringLiteral("[files...]"));
    const QCommandLineOption enqueueOption(
        {QStringLiteral("e"), QStringLiteral("enqueue")},
        QStringLiteral("Add the files to the playlist instead of replacing it."));
    const QCommandLineOption newInstanceOption(
        QStringLiteral("new-instance"),
        QStringLiteral("Start a separate PULSE even if one is already running."));
    parser.addOption(enqueueOption);
    parser.addOption(newInstanceOption);
    parser.process(app);

    // One PULSE per user: a second launch (a double click on a file, "Open with", the command line)
    // hands what it was asked to the running one, which shows its window, and exits at once. The
    // check comes before anything is read or created; if it cannot be settled this one just runs.
    // Relative paths are taken from the directory the command was run in.
    const pulse::platform::LaunchRequest launch{parser.positionalArguments(), QDir::currentPath(),
                                                parser.isSet(enqueueOption)};
    pulse::platform::SingleInstance instance(pulse::platform::SingleInstance::defaultServerName(),
                                             pulse::platform::SingleInstance::defaultLockPath());
    if (!parser.isSet(newInstanceOption) &&
        instance.acquire(launch) == pulse::platform::SingleInstance::Outcome::Forwarded) {
        return 0;
    }

    // User preferences (QML singleton `Settings`). Created first: everything below restores from
    // it.
    pulse::settings::Settings settings(pulse::settings::Settings::defaultFilePath());

    // Created before the engine so that the UI language is applied before any QML is evaluated.
    pulse::ui::LanguageManager languageManager(pulse::ui::LanguageManager::defaultResourceDir());
    languageManager.setLanguage(settings.language());
    // The language selector drives the manager; the choice is persisted from here.
    QObject::connect(
        &languageManager, &pulse::ui::LanguageManager::languageChanged, &settings,
        [&settings, &languageManager] { settings.setLanguage(languageManager.language()); });

    // The look (QML singleton `Theme`) and the skin selector that drives it (`SkinManager`). The
    // skin named by the preferences is applied now, before any QML is evaluated; if it is gone or
    // broken the built-in one is used and the preference is left alone (the selector says so).
    // Only a choice made in the selector is remembered.
    pulse::ui::Theme theme(nullptr);
    pulse::ui::SkinManager skinManager(
        pulse::skins::SkinCatalog(pulse::ui::SkinManager::builtinSkinsDir(),
                                  pulse::skins::SkinCatalog::defaultUserDir()),
        theme);
    skinManager.start(settings.skin());
    // "Reduce animations": the theme gives every transition its length (0 when reduced).
    theme.setReduceMotion(settings.reduceMotion());
    QObject::connect(&settings, &pulse::settings::Settings::reduceMotionChanged, &theme,
                     [&settings, &theme] { theme.setReduceMotion(settings.reduceMotion()); });
    QObject::connect(&skinManager, &pulse::ui::SkinManager::skinChosen, &settings,
                     [&settings](const QString& id) { settings.setSkin(id); });

    // Audio engine + its QML controller (QML singleton `PlayerController`). The saved output device
    // is tried first; if it is absent (unplugged, other machine) the engine plays on the system
    // default and the preference is left alone, so the device is used again as soon as it is back.
    pulse::audio::EngineOptions audioOptions;
    audioOptions.outputDeviceId = settings.outputDevice().toStdString();
    pulse::ui::PlayerController player(std::make_unique<pulse::audio::AudioEngine>(audioOptions));
    // Volume and balance are restored, then remembered (`Settings` writes them once a drag
    // settles).
    player.setVolume(settings.volume());
    player.setBalance(settings.balance());
    QObject::connect(&player, &pulse::ui::PlayerController::volumeChanged, &settings,
                     [&settings, &player] { settings.setVolume(player.volume()); });
    QObject::connect(&player, &pulse::ui::PlayerController::balanceChanged, &settings,
                     [&settings, &player] { settings.setBalance(player.balance()); });
    // Only an explicit choice is remembered, not a fallback the engine made by itself.
    QObject::connect(&player, &pulse::ui::PlayerController::outputDeviceChosen, &settings,
                     [&settings](const QString& id) { settings.setOutputDevice(id); });

    // Shuffle and repeat are restored, then remembered.
    player.setShuffle(settings.shuffle());
    player.setRepeat(static_cast<pulse::ui::PlayerController::RepeatMode>(settings.repeat()));
    QObject::connect(&player, &pulse::ui::PlayerController::shuffleChanged, &settings,
                     [&settings, &player] { settings.setShuffle(player.shuffle()); });
    QObject::connect(
        &player, &pulse::ui::PlayerController::repeatChanged, &settings,
        [&settings, &player] { settings.setRepeat(static_cast<int>(player.repeat())); });

    // The playlist view of the player's queue (QML singleton `Playlist`). Declared after the
    // player, so it is destroyed first.
    pulse::ui::PlaylistModel playlist(player);

    // The list the user left is put back (nothing is loaded or played), then kept up to date. It
    // is an M3U8 file next to the preferences. Declared after the player: it writes once more as
    // it is destroyed, while the player still holds the list.
    pulse::ui::PlaylistPersistence playlistFile(
        player,
        QFileInfo(settings.filePath()).absoluteDir().filePath(QStringLiteral("playlist.m3u8")));
    playlistFile.restore();

    // The media library (QML singleton `Library`): the folders the user watches, scanned in the
    // background, and the lists the library module shows. Declared after the player, which it
    // plays through, so it is destroyed first (it stops its scanner thread then).
    pulse::ui::LibraryController library(player, pulse::library::LibraryDatabase::defaultPath());

    // The online services (lyrics from LRCLIB, covers from MusicBrainz / Cover Art Archive), and
    // the cache of their answers. Both are idle: a request is only made when the user turned the
    // lookup on (Options ▸ Online lookup; off by default) and a module needs something it does not
    // have. The client makes its network object at the first request, so an installation that never
    // turns the lookup on never touches the network. Declared before the controllers that use them,
    // so they are destroyed after them (the controllers cancel their requests as they go).
    pulse::online::OnlineClient onlineClient;
    pulse::online::OnlineCache onlineCache(pulse::online::OnlineCache::defaultDirectory());

    // The lyrics of the loaded track (QML singleton `Lyrics`): looked for only while the Lyrics
    // module is shown. Declared after the player, so it is destroyed first.
    pulse::ui::LyricsController lyrics(player);
    lyrics.setOnlineService(&onlineClient, &onlineCache);
    lyrics.setOnlineEnabled(settings.onlineLyrics());
    QObject::connect(&settings, &pulse::settings::Settings::onlineLyricsChanged, &lyrics,
                     [&settings, &lyrics] { lyrics.setOnlineEnabled(settings.onlineLyrics()); });

    // The waveform of the loaded track (QML singleton `Waveform`): decoded only while the Waveform
    // Seeker module is shown. Declared after the player, so it is destroyed first (it stops its
    // thread then).
    pulse::ui::WaveformController waveform(player);

    // The spectrum feed (QML singleton `Spectrum`): idle until a view sets `Spectrum.enabled`.
    // Declared after the player, so it is destroyed first.
    pulse::ui::SpectrumProvider spectrum(player);

    // The equaliser (QML singleton `EqualizerController`): restored from the preferences, then
    // remembered on every change (`Settings` writes once a drag settles). Declared after the
    // player, so it is destroyed first.
    static_assert(pulse::settings::kEqualizerBandCount == pulse::audio::kEqualizerBands);
    // The user's presets sit next to the preferences. Declared before the controller, which holds
    // a pointer to it.
    pulse::settings::UserPresetStore userPresets(
        QFileInfo(settings.filePath()).absoluteDir().filePath(QStringLiteral("eq-presets.json")));
    pulse::ui::EqualizerController equalizer(player);
    equalizer.setPresetStore(&userPresets);
    {
        const pulse::settings::EqualizerState saved = settings.equalizer();
        equalizer.restore(saved.enabled, saved.autoPreamp, saved.preampDb,
                          QList<double>(saved.bandsDb.begin(), saved.bandsDb.end()));
    }
    QObject::connect(&equalizer, &pulse::ui::EqualizerController::changed, &settings,
                     [&settings, &equalizer] {
                         pulse::settings::EqualizerState state;
                         state.enabled = equalizer.enabled();
                         state.autoPreamp = equalizer.autoPreamp();
                         state.preampDb = equalizer.preamp();
                         const QList<double> bands = equalizer.bands();
                         std::copy(bands.begin(), bands.end(), state.bandsDb.begin());
                         settings.setEqualizer(state);
                     });

    // The notification-area icon's rules (QML singleton `Tray`; `Main.qml` shows the icon): whether
    // the windows are hidden into it and whether closing the window hides or quits. It follows the
    // two preferences; whether the desktop has a notification area is told by the icon itself.
    // When the session is ending a close is a close (a refused one would stop the logout).
    pulse::ui::TrayController tray(nullptr);
    tray.setIconWanted(settings.trayIcon());
    tray.setCloseToTray(settings.closeToTray());
    QObject::connect(&settings, &pulse::settings::Settings::trayIconChanged, &tray,
                     [&settings, &tray] { tray.setIconWanted(settings.trayIcon()); });
    QObject::connect(&settings, &pulse::settings::Settings::closeToTrayChanged, &tray,
                     [&settings, &tray] { tray.setCloseToTray(settings.closeToTray()); });
#ifndef QT_NO_SESSIONMANAGER
    QObject::connect(
        &app, &QGuiApplication::commitDataRequest, &tray, [&tray] { tray.setSessionEnding(); },
        Qt::DirectConnection);
#endif

    // Where the window was left (QML singleton `WindowMemory`; `Main.qml` gives it the window).
    pulse::ui::WindowMemory windowMemory(settings);
    // The windows of the detached layout (QML singleton `WindowGroup`): moved together, stuck to
    // each other.
    pulse::ui::WindowGroup windowGroup(settings);

    // The covers of the tracks (thumbnails cached on disk, tags read on demand). Declared before
    // the engine, which owns the image provider that uses it, so it outlives it. The cache is
    // brought back under its size limit in the background (the pool waits for that at exit, before
    // the store goes).
    pulse::cover::CoverStore covers(pulse::cover::CoverStore::defaultDirectory());
    QThreadPool housekeeping;
    housekeeping.setMaxThreadCount(1);
    housekeeping.start([&covers, &onlineCache] {
        covers.trim();
        onlineCache.trim();
    });

    // The cover of the loaded track fetched online when it has none (Album Art module only; see the
    // lyrics above for what turns it on). After the store it writes to, so it goes first.
    pulse::ui::OnlineCoverController onlineCover(player, covers);
    onlineCover.setOnlineService(&onlineClient, &onlineCache);
    onlineCover.setOnlineEnabled(settings.onlineCovers());
    QObject::connect(
        &settings, &pulse::settings::Settings::onlineCoversChanged, &onlineCover,
        [&settings, &onlineCover] { onlineCover.setOnlineEnabled(settings.onlineCovers()); });

    // When the desktop is told that the track changed (QML singleton `TrackNotifier`; the Windows
    // tray icon shows it, on Linux the notification server below). Off until the user asks.
    // Declared before the media session, whose state it reads.
    pulse::ui::TrackNotifier trackNotifier(nullptr);
    trackNotifier.setEnabled(settings.trackNotifications());
    QObject::connect(
        &settings, &pulse::settings::Settings::trackNotificationsChanged, &trackNotifier,
        [&settings, &trackNotifier] { trackNotifier.setEnabled(settings.trackNotifications()); });
    // A track the user is looking at needs no announcement.
    trackNotifier.setAppActive(app.applicationState() == Qt::ApplicationActive);
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &trackNotifier,
                     [&trackNotifier](Qt::ApplicationState state) {
                         trackNotifier.setAppActive(state == Qt::ApplicationActive);
                     });
#ifdef PULSE_PLATFORM_NOTIFICATIONS
    pulse::platform::DesktopNotifier desktopNotifier(name, appId);
    QObject::connect(&trackNotifier, &pulse::ui::TrackNotifier::notificationRequested,
                     &desktopNotifier, &pulse::platform::DesktopNotifier::notify);
#endif

#if defined(PULSE_PLATFORM_MPRIS) || defined(PULSE_PLATFORM_SMTC)
    // PULSE in the desktop's media controls: the track, its cover and where it is go out, play /
    // pause / next / seek come back. Linux: MPRIS2 (Plasma's media widget, KDE Connect, the media
    // keys, `playerctl`…; volume too). Windows: the System Media Transport Controls (the media
    // flyout, the lock screen, the media keys; the controls need the main window, attached below).
    // Without a session bus / without the controls it is simply not there. A cover fetched online
    // earlier is offered too (the cache is only read: nothing is ever asked for the desktop).
    // Declared after everything it uses, so it goes first.
#if defined(PULSE_PLATFORM_MPRIS)
    pulse::platform::MprisService mediaBackend(appId);
    pulse::platform::MediaSession& mediaSessionImpl = mediaBackend;
#else
    pulse::platform::WinrtSmtcBackend smtcBackend;
    pulse::platform::SmtcSession smtcSession(smtcBackend);
    pulse::platform::MediaSession& mediaSessionImpl = smtcSession;
#endif
    pulse::ui::MediaSessionController mediaSession(player, mediaSessionImpl, covers);
    QObject::connect(&mediaSession, &pulse::ui::MediaSessionController::published, &trackNotifier,
                     &pulse::ui::TrackNotifier::onState);
    mediaSession.setOnlineCache(&onlineCache);
    mediaSession.setOnlineEnabled(settings.onlineCovers());
    QObject::connect(
        &settings, &pulse::settings::Settings::onlineCoversChanged, &mediaSession,
        [&settings, &mediaSession] { mediaSession.setOnlineEnabled(settings.onlineCovers()); });
    QObject::connect(&onlineCover, &pulse::ui::OnlineCoverController::changed, &mediaSession,
                     [&mediaSession] { mediaSession.refreshArt(); });
    // Raise / Quit from the desktop (MPRIS only: SMTC has neither) go the way the
    // notification-area icon's menu does.
    QObject::connect(&mediaSessionImpl, &pulse::platform::MediaSession::raiseRequested, &tray,
                     &pulse::ui::TrayController::showWindow);
    QObject::connect(&mediaSessionImpl, &pulse::platform::MediaSession::quitRequested, &tray,
                     &pulse::ui::TrayController::quit);
#endif

    QQmlApplicationEngine engine;
    // `image://pulse-cover/<id>`: the cover of an audio file (see `Covers.url` in QML).
    engine.addImageProvider(QString::fromLatin1(pulse::ui::CoverImageProvider::kProviderName),
                            new pulse::ui::CoverImageProvider(covers));
    // `image://pulse-icons/<name>?color=<rrggbb>`: built-in SVG icons tinted with a theme colour.
    engine.addImageProvider(QStringLiteral("pulse-icons"), new pulse::ui::IconProvider);
    // `image://pulse-skin-preview/<skin id>`: the preview image a skin declares.
    engine.addImageProvider(QStringLiteral("pulse-skin-preview"),
                            skinManager.createPreviewProvider());
    languageManager.setEngine(&engine);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    // The QML module "Pulse" is built with NO_RESOURCE_TARGET_PATH (its files sit at the root of
    // the resources, ":/Main.qml"), so it cannot be found by name once the executable is on its
    // own: only the build folder's "Pulse/qmldir" next to it made `loadFromModule("Pulse", "Main")`
    // work. Load the main file by its resource URL instead; its sibling types resolve from ":/".
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
#if defined(PULSE_PLATFORM_SMTC)
    // The transport controls hang on a window: the main one.
    if (!engine.rootObjects().isEmpty()) {
        smtcBackend.attach(qobject_cast<QWindow*>(engine.rootObjects().constFirst()));
    }
#endif

    // What the library knew is listed, and the watched folders are looked at again for new, changed
    // and removed files (in the background; cheap when nothing changed).
    // Following the folders is the user's choice (Options menu), remembered.
    library.setWatching(settings.libraryWatch());
    QObject::connect(&settings, &pulse::settings::Settings::libraryWatchChanged, &library,
                     [&settings, &library] { library.setWatching(settings.libraryWatch()); });
    library.start();

    // What this launch was asked to play (files and folders named on the command line replace the
    // playlist and start playing; `--enqueue` adds to it), then what later launches ask: they
    // arrive here from `SingleInstance`, and bring the window to the front.
    pulse::ui::LaunchHandler launchHandler(player);
    launchHandler.handle(launch);
    QObject::connect(&launchHandler, &pulse::ui::LaunchHandler::showRequested, &tray,
                     &pulse::ui::TrayController::showWindow);
    QObject::connect(&instance, &pulse::platform::SingleInstance::launchRequested, &launchHandler,
                     &pulse::ui::LaunchHandler::handle);

    return QGuiApplication::exec();
}
