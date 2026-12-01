qt_add_executable(pulse main.cpp)

# QML sources live in the top-level qml/ directory; alias them to relative resource paths.
# The properties must be set before qt_add_qml_module() consumes the files. All files are kept flat
# (same directory) so that they see each other without extra imports. The theme (`Theme` singleton)
# comes from the C++ module Pulse.Ui.
set(PULSE_QML_FILES
    Main.qml
    AboutDialog.qml
    AlbumArtModule.qml
    BigClockModule.qml
    CoverImage.qml
    DetachedWindow.qml
    DigitalClock.qml
    EqualizerModule.qml
    GlassPanel.qml
    Icon.qml
    IconButton.qml
    LibraryModule.qml
    LibraryPane.qml
    LyricsModule.qml
    MarqueeText.qml
    MediaDropArea.qml
    MiniPlayer.qml
    OnlineConsentDialog.qml
    ModuleDock.qml
    ModuleHeader.qml
    PlayerActions.qml
    PlayerMenuBar.qml
    PlayerModule.qml
    PlaylistModule.qml
    PulseAction.qml
    PulseDialog.qml
    PulseMenu.qml
    PulseMenuBarItem.qml
    PulseMenuItem.qml
    PulseMenuSeparator.qml
    PulseSlider.qml
    PulseTextButton.qml
    PulseToolTip.qml
    ResizeHandles.qml
    ShortcutsDialog.qml
    SkinsDialog.qml
    TitleBar.qml
    TrayIcon.qml
    WaveformModule.qml
)
# The Windows notification-area icon uses Qt Labs Platform, which nothing else needs: its file is only built there.
if(WIN32)
    list(APPEND PULSE_QML_FILES TrayBackendWindows.qml)
endif()
set(PULSE_QML_PATHS "")
foreach(qml_file IN LISTS PULSE_QML_FILES)
    set(qml_path "${PROJECT_SOURCE_DIR}/qml/${qml_file}")
    set_source_files_properties("${qml_path}" PROPERTIES QT_RESOURCE_ALIAS "${qml_file}")
    list(APPEND PULSE_QML_PATHS "${qml_path}")
endforeach()
qt_add_qml_module(pulse
    URI Pulse
    VERSION 1.0
    QML_FILES ${PULSE_QML_PATHS}
    NO_RESOURCE_TARGET_PATH
)

# Translations: English is the source language; French is compiled from the .ts file into ":/i18n/pulse_fr.qm".
# `cmake --build <dir> --target update_translations` refreshes the .ts files from the sources.
qt_add_translations(pulse
    TS_FILES "${PROJECT_SOURCE_DIR}/resources/translations/pulse_fr.ts"
    RESOURCE_PREFIX "/i18n"
    LUPDATE_OPTIONS -locations none -no-obsolete
)

# Static QML modules "Pulse.Ui" and "Pulse.Settings": link both the backing library and its plugin.
target_link_libraries(pulse PRIVATE
    pulse::core
    pulse::cover
    pulse::online
    pulse::playlist
    pulse::settings
    pulse_settingsplugin
    pulse::ui
    pulse_uiplugin
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
)
pulse_enable_warnings(pulse)

if(WIN32)
    set_target_properties(pulse PROPERTIES WIN32_EXECUTABLE ON)
endif()

# Linux: what a desktop needs to know PULSE (ADR-0048): the launcher entry that makes it an "Open with" choice for audio
# files (and a "Add to the PULSE playlist" action), and its icon, both named after the application id. The RPM and the
# Flatpak (11.3) install the same files.
if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)
    install(TARGETS pulse RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES "${PROJECT_SOURCE_DIR}/resources/linux/org.pulseplayer.Pulse.desktop"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
    install(FILES "${PROJECT_SOURCE_DIR}/resources/icons/app/pulse.png"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/128x128/apps"
            RENAME "org.pulseplayer.Pulse.png")
endif()
