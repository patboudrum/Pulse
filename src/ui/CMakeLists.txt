# pulse_ui: C++ view-models exposed to QML (module "Pulse.Ui"). The only layer bridging libraries to QML.
qt_add_library(pulse_ui STATIC)
add_library(pulse::ui ALIAS pulse_ui)

# The built-in skins (every folder of /skins: skin.json, preview.png, icons/, fonts/) are embedded in the module
# resources as ":/qt/qml/Pulse/Ui/skins/<id>/...". Adding a folder there and re-running CMake is all it takes.
file(GLOB_RECURSE PULSE_SKIN_FILES CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/skins/*.json" "${PROJECT_SOURCE_DIR}/skins/*.png" "${PROJECT_SOURCE_DIR}/skins/*.svg"
    "${PROJECT_SOURCE_DIR}/skins/*.ttf" "${PROJECT_SOURCE_DIR}/skins/*.otf")
set(PULSE_BUILTIN_SKINS "")
foreach(skin_file IN LISTS PULSE_SKIN_FILES)
    file(RELATIVE_PATH skin_rel "${PROJECT_SOURCE_DIR}" "${skin_file}")
    set_source_files_properties("${skin_file}" PROPERTIES QT_RESOURCE_ALIAS "${skin_rel}")
    list(APPEND PULSE_BUILTIN_SKINS "${skin_file}")
endforeach()

# Built-in icons (Lucide, ISC / MIT): embedded as ":/qt/qml/Pulse/Ui/icons/lucide/<name>.svg" and served by
# IconProvider (image://pulse-icons/<name>?color=<rrggbb>).
file(GLOB PULSE_ICON_FILES CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/resources/icons/lucide/*.svg")
set(PULSE_ICON_RESOURCES "")
foreach(icon_file IN LISTS PULSE_ICON_FILES)
    get_filename_component(icon_name "${icon_file}" NAME)
    set_source_files_properties("${icon_file}" PROPERTIES QT_RESOURCE_ALIAS "icons/lucide/${icon_name}")
    list(APPEND PULSE_ICON_RESOURCES "${icon_file}")
endforeach()

# The application icon (the notification-area icon, later the window / package icon): embedded as
# ":/qt/qml/Pulse/Ui/icons/app/pulse.png". Redrawn by resources/icons/app/make_icon.py.
set_source_files_properties("${PROJECT_SOURCE_DIR}/resources/icons/app/pulse.png" PROPERTIES QT_RESOURCE_ALIAS "icons/app/pulse.png")
list(APPEND PULSE_ICON_RESOURCES "${PROJECT_SOURCE_DIR}/resources/icons/app/pulse.png")

# Bundled fonts (Inter, JetBrains Mono; SIL OFL 1.1): embedded as ":/qt/qml/Pulse/Ui/fonts/<family>/<file>" and
# registered at start-up by registerBundledFonts().
file(GLOB_RECURSE PULSE_FONT_FILES CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/resources/fonts/*.ttf" "${PROJECT_SOURCE_DIR}/resources/fonts/*.txt")
set(PULSE_FONT_RESOURCES "")
foreach(font_file IN LISTS PULSE_FONT_FILES)
    file(RELATIVE_PATH font_rel "${PROJECT_SOURCE_DIR}/resources" "${font_file}")
    set_source_files_properties("${font_file}" PROPERTIES QT_RESOURCE_ALIAS "${font_rel}")
    list(APPEND PULSE_FONT_RESOURCES "${font_file}")
endforeach()

qt_add_qml_module(pulse_ui
    URI Pulse.Ui
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Pulse/Ui"
    SOURCES
        CoverImageProvider.cpp
        CoverImageProvider.h
        DisplayFormat.cpp
        DisplayFormat.h
        EqualizerController.cpp
        EqualizerController.h
        Fonts.cpp
        Fonts.h
        FsPath.h
        IconProvider.cpp
        IconProvider.h
        LanguageManager.cpp
        LanguageManager.h
        LaunchHandler.cpp
        LaunchHandler.h
        LibraryController.cpp
        LibraryController.h
        LibraryModels.cpp
        LibraryModels.h
        LyricsController.cpp
        LyricsController.h
        MediaSessionController.cpp
        MediaSessionController.h
        OnlineCoverController.cpp
        OnlineCoverController.h
        OnlineTrack.h
        PlayerController.cpp
        PlayerController.h
        PlaylistModel.cpp
        PlaylistModel.h
        PlaylistPersistence.cpp
        PlaylistPersistence.h
        SkinManager.cpp
        SkinManager.h
        SpectrumGeometry.cpp
        SpectrumGeometry.h
        SpectrumProvider.cpp
        SpectrumProvider.h
        SpectrumView.cpp
        SpectrumView.h
        SystemTray.cpp
        SystemTray.h
        Theme.cpp
        Theme.h
        TrackNotifier.cpp
        TrackNotifier.h
        TrayController.cpp
        TrayController.h
        WaveformController.cpp
        WaveformController.h
        WaveformView.cpp
        WaveformView.h
        WindowChrome.cpp
        WindowChrome.h
        WindowGroup.cpp
        WindowGroup.h
        WindowMemory.cpp
        WindowMemory.h
        WindowScreens.h
    RESOURCES
        ${PULSE_BUILTIN_SKINS}
        ${PULSE_ICON_RESOURCES}
        ${PULSE_FONT_RESOURCES}
)

target_include_directories(pulse_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_ui PUBLIC cxx_std_20)
target_link_libraries(pulse_ui PUBLIC
    pulse::audio
    pulse::core
    pulse::cover
    pulse::library
    pulse::lyrics
    pulse::metadata
    pulse::online
    pulse::platform
    pulse::playback
    pulse::playlist
    pulse::settings
    pulse::skins
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
)
pulse_enable_warnings(pulse_ui)
