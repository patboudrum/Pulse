# pulse_audio: the audio engine (decoding, ring buffer, output device). Qt-free, no dependency on
# the UI layer. miniaudio (header-only, from vcpkg) and FFmpeg are implementation details: their
# headers are never included by public headers of this module.
find_path(PULSE_MINIAUDIO_INCLUDE_DIR miniaudio.h
    PATH_SUFFIXES miniaudio
    REQUIRED)

# The miniaudio implementation lives in its own translation unit, compiled without the project's
# warning policy (third-party code) and with the features we do not use switched off.
add_library(pulse_miniaudio STATIC miniaudio_impl.cpp)
target_include_directories(pulse_miniaudio SYSTEM PUBLIC "${PULSE_MINIAUDIO_INCLUDE_DIR}")
target_compile_definitions(pulse_miniaudio PUBLIC
    MA_NO_ENCODING
    MA_NO_GENERATION
    MA_NO_RESOURCE_MANAGER
    MA_NO_NODE_GRAPH
    MA_NO_ENGINE)
find_package(Threads REQUIRED)
target_link_libraries(pulse_miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

# KissFFT (BSD-3-Clause): single-precision real FFT for the spectrum analyzer. From vcpkg (or any install that
# ships its CMake config); if there is none (a distribution package build: Fedora has no KISS FFT package) the
# unmodified copy in third_party/kissfft is compiled instead (ADR-0051).
find_package(kissfft CONFIG QUIET)
if(NOT TARGET kissfft::kissfft-float)
    message(STATUS "PULSE: no installed KISS FFT, using the copy in third_party/kissfft")
    enable_language(C)
    set(PULSE_KISSFFT_DIR "${PROJECT_SOURCE_DIR}/third_party/kissfft")
    add_library(pulse_kissfft STATIC "${PULSE_KISSFFT_DIR}/kiss_fft.c" "${PULSE_KISSFFT_DIR}/kiss_fftr.c")
    target_include_directories(pulse_kissfft SYSTEM PUBLIC "${PULSE_KISSFFT_DIR}")
    set_target_properties(pulse_kissfft PROPERTIES POSITION_INDEPENDENT_CODE ON)
    add_library(kissfft::kissfft-float ALIAS pulse_kissfft)
endif()

add_library(pulse_audio STATIC
    AudioEngine.cpp
    AudioEngine.h
    ChannelGains.h
    Decoder.cpp
    Decoder.h
    Equalizer.cpp
    Equalizer.h
    FfmpegDecoder.cpp
    MiniaudioDecoder.cpp
    RingBuffer.h
    SpectrumAnalyzer.cpp
    SpectrumAnalyzer.h
    SpectrumService.cpp
    SpectrumService.h
    SpscQueue.h
    WaveformAnalyzer.cpp
    WaveformAnalyzer.h
)
add_library(pulse::audio ALIAS pulse_audio)

target_include_directories(pulse_audio PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_audio PUBLIC cxx_std_20)
target_link_libraries(pulse_audio PRIVATE pulse_miniaudio pulse::ffmpeg kissfft::kissfft-float)
target_link_libraries(pulse_audio PUBLIC Threads::Threads)
pulse_enable_warnings(pulse_audio)

# This module is Qt-free: no moc.
set_target_properties(pulse_miniaudio pulse_audio PROPERTIES AUTOMOC OFF)
