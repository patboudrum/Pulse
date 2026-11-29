# pulse_lyrics: finds and parses the lyrics of an audio file (a .lrc file next to it, the tags, a .txt file next to
# it). Qt Core only, no QML; the tags are read by pulse_metadata. `LyricsController` (src/ui) serves them to QML.
add_library(pulse_lyrics STATIC
    Lyrics.cpp
    Lyrics.h
)
add_library(pulse::lyrics ALIAS pulse_lyrics)

target_include_directories(pulse_lyrics PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_lyrics PUBLIC cxx_std_20)
target_link_libraries(pulse_lyrics PUBLIC Qt6::Core)
target_link_libraries(pulse_lyrics PRIVATE pulse::metadata)
pulse_enable_warnings(pulse_lyrics)
