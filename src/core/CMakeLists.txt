# pulse_core: Qt-free foundations (app info, paths, logging...) shared by all modules.
add_library(pulse_core STATIC
    AppInfo.cpp
    AppInfo.h
    MemoryTrim.cpp
    MemoryTrim.h
    PortableMode.cpp
    PortableMode.h
)
add_library(pulse::core ALIAS pulse_core)

target_include_directories(pulse_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_core PUBLIC cxx_std_20)
target_compile_definitions(pulse_core PRIVATE
    PULSE_VERSION_STRING="${PROJECT_VERSION}"
    PULSE_APP_ID="org.pulseplayer.Pulse"
)
pulse_enable_warnings(pulse_core)
