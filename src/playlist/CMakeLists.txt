# pulse_playlist: turns what the user hands over (files, folders, command-line arguments) into an ordered
# list of audio files to queue. Qt Core only (no GUI, no QML), independent of the audio engine, so it is
# unit-tested on its own; the M3U/M3U8/PLS reader and writer (phase 5.3) live here too.
add_library(pulse_playlist STATIC
    MediaFiles.cpp
    MediaFiles.h
    NaturalCollator.cpp
    NaturalCollator.h
    PlaylistFile.cpp
    PlaylistFile.h
)
add_library(pulse::playlist ALIAS pulse_playlist)

target_include_directories(pulse_playlist PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_playlist PUBLIC cxx_std_20)
target_link_libraries(pulse_playlist PUBLIC Qt6::Core)
pulse_enable_warnings(pulse_playlist)

set_target_properties(pulse_playlist PROPERTIES AUTOMOC OFF)
