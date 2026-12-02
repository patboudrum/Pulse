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
    # The icon of pulse.exe (Explorer, the taskbar, the installer's shortcuts) and the version / name shown in
    # its properties, as a resource script made from the project version (ADR-0051).
    enable_language(RC)
    set(PULSE_ICON_FILE "${PROJECT_SOURCE_DIR}/resources/icons/app/pulse.ico")
    set(PULSE_RC_VERSION "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0")
    configure_file("${PROJECT_SOURCE_DIR}/resources/windows/pulse.rc.in" "${CMAKE_CURRENT_BINARY_DIR}/pulse.rc" @ONLY)
    target_sources(pulse PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/pulse.rc")
endif()

# Linux: what a desktop needs to know PULSE (ADR-0048): the launcher entry that makes it an "Open with" choice for audio
# files (and a "Add to the PULSE playlist" action), and its icon, both named after the application id. The RPM and the
# Flatpak (11.3, packaging/) install the same files with `cmake --install`.
if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)
    install(TARGETS pulse RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES "${PROJECT_SOURCE_DIR}/resources/linux/org.pulseplayer.Pulse.desktop"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
    # The icon in every size of the theme (pulse.png is the 128 px one) and the scalable one, then the AppStream
    # description (software centres, the Flatpak).
    foreach(size 16 32 48 64 128 256 512)
        if(size EQUAL 128)
            set(icon_file "pulse.png")
        else()
            set(icon_file "pulse-${size}.png")
        endif()
        install(FILES "${PROJECT_SOURCE_DIR}/resources/icons/app/${icon_file}"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps"
                RENAME "org.pulseplayer.Pulse.png")
    endforeach()
    install(FILES "${PROJECT_SOURCE_DIR}/resources/icons/app/pulse.svg"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps"
            RENAME "org.pulseplayer.Pulse.svg")
    install(FILES "${PROJECT_SOURCE_DIR}/resources/linux/org.pulseplayer.Pulse.metainfo.xml"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo")
endif()
