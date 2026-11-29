# pulse_metadata: reads tags and technical properties of audio files (TagLib). Qt-free, independent of
# the audio engine; the library scanner (step 8) and the cover/lyrics modules (step 9) build on it.
# EmbeddedCover (9.1) pulls the picture out of the tags, EmbeddedLyrics (9.2) the lyrics.
add_library(pulse_metadata STATIC
    EmbeddedCover.cpp
    EmbeddedCover.h
    EmbeddedLyrics.cpp
    EmbeddedLyrics.h
    TagReader.cpp
    TagReader.h
)
add_library(pulse::metadata ALIAS pulse_metadata)

target_include_directories(pulse_metadata PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_metadata PUBLIC cxx_std_20)
target_link_libraries(pulse_metadata PRIVATE pulse::taglib)
pulse_enable_warnings(pulse_metadata)

# This module is Qt-free: no moc.
set_target_properties(pulse_metadata PROPERTIES AUTOMOC OFF)
