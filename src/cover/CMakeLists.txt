# pulse_cover: finds the cover of an audio file (the picture in its tags, or cover.jpg / folder.jpg / front.png
# next to it) and caches its thumbnail on disk. Qt Core + Gui (decoding, scaling), no QML; the tags are read
# by pulse_metadata. `CoverImageProvider` (src/ui) serves the thumbnails to QML.
add_library(pulse_cover STATIC
    CoverStore.cpp
    CoverStore.h
)
add_library(pulse::cover ALIAS pulse_cover)

target_include_directories(pulse_cover PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_cover PUBLIC cxx_std_20)
target_link_libraries(pulse_cover PUBLIC Qt6::Core Qt6::Gui)
target_link_libraries(pulse_cover PRIVATE pulse::core pulse::metadata)
pulse_enable_warnings(pulse_cover)
