# pulse_playback: playing order of a track list (next / previous, shuffle, repeat). Pure logic:
# Qt-free and independent of the audio engine, so it is unit-tested on its own and the playlist
# (step 5) can reuse it.
add_library(pulse_playback STATIC
    PlayQueue.cpp
    PlayQueue.h
)
add_library(pulse::playback ALIAS pulse_playback)

target_include_directories(pulse_playback PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_playback PUBLIC cxx_std_20)
pulse_enable_warnings(pulse_playback)

# This module is Qt-free: no moc.
set_target_properties(pulse_playback PROPERTIES AUTOMOC OFF)
