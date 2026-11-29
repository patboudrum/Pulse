# Third-party libraries that are not header-only: FFmpeg (decoding) and TagLib (tags).
#
# Defines the imported targets `pulse::ffmpeg` and `pulse::taglib`. Where they come from depends on the
# platform (docs/DECISIONS.md, ADR-0012):
#  - Linux: the distribution's own development packages, found through pkg-config. Fedora:
#    `ffmpeg-devel taglib-devel` (FFmpeg from RPM Fusion); Debian/Ubuntu: `libavformat-dev libavcodec-dev
#    libswresample-dev libavutil-dev libtag1-dev`. Needs FFmpeg >= 6.1 and TagLib >= 2.0 (embedded pictures use
#    `complexProperties`, new in TagLib 2; Ubuntu 24.04 only has 1.13, so CI builds TagLib from source).
#  - Windows: vcpkg (`vcpkg.json`: ffmpeg without GPL/nonfree features, taglib).
include_guard(GLOBAL)

if(WIN32)
    find_package(FFMPEG REQUIRED)
    add_library(pulse_ffmpeg INTERFACE)
    target_include_directories(pulse_ffmpeg SYSTEM INTERFACE ${FFMPEG_INCLUDE_DIRS})
    target_link_directories(pulse_ffmpeg INTERFACE ${FFMPEG_LIBRARY_DIRS})
    target_link_libraries(pulse_ffmpeg INTERFACE ${FFMPEG_LIBRARIES})

    find_package(TagLib CONFIG REQUIRED)
    add_library(pulse_taglib INTERFACE)
    target_link_libraries(pulse_taglib INTERFACE TagLib::tag)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PULSE_FFMPEG_PC REQUIRED IMPORTED_TARGET
        libavformat>=60.16 libavcodec>=60.31 libswresample>=4.12 libavutil>=58.29)
    pkg_check_modules(PULSE_TAGLIB_PC REQUIRED IMPORTED_TARGET taglib>=2.0)
    add_library(pulse_ffmpeg INTERFACE)
    target_link_libraries(pulse_ffmpeg INTERFACE PkgConfig::PULSE_FFMPEG_PC)
    add_library(pulse_taglib INTERFACE)
    target_link_libraries(pulse_taglib INTERFACE PkgConfig::PULSE_TAGLIB_PC)
endif()

add_library(pulse::ffmpeg ALIAS pulse_ffmpeg)
add_library(pulse::taglib ALIAS pulse_taglib)
