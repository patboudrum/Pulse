# pulse_settings: user preferences and their persistence (INI file). Exposed to QML as the
# singleton "Settings" of the module "Pulse.Settings". No dependency on the UI layer.
qt_add_library(pulse_settings STATIC)
add_library(pulse::settings ALIAS pulse_settings)

qt_add_qml_module(pulse_settings
    URI Pulse.Settings
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Pulse/Settings"
    SOURCES
        EqualizerPresets.cpp
        EqualizerPresets.h
        Settings.cpp
        Settings.h
        WindowPlacement.cpp
        WindowPlacement.h
        WindowSnap.cpp
        WindowSnap.h
)

target_include_directories(pulse_settings PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_settings PUBLIC cxx_std_20)
target_link_libraries(pulse_settings PUBLIC
    Qt6::Core
    Qt6::Qml
)
target_link_libraries(pulse_settings PRIVATE pulse::core)
pulse_enable_warnings(pulse_settings)
