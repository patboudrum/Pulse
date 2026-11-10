cmake_minimum_required(VERSION 3.24)

project(PULSE
    VERSION 0.1.0
    DESCRIPTION "PULSE - a modern, skinnable desktop media player inspired by classic players"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)

option(PULSE_BUILD_TESTS "Build unit and integration tests" ON)
option(PULSE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(PULSE_ENABLE_CLANG_TIDY "Run clang-tidy during the build" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(PulseWarnings)
include(PulseThirdParty)

# Qt 6.8 LTS is the minimum supported version (see docs/DECISIONS.md, ADR-0001).
# LinguistTools provides lrelease/lupdate (Fedora: qt6-qttools-devel) for the FR/EN translations.
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick Sql LinguistTools)
# QML modules live under the default ":/qt/qml/" resource prefix.
qt_policy(SET QTP0001 NEW)

if(PULSE_ENABLE_CLANG_TIDY)
    find_program(PULSE_CLANG_TIDY_EXE NAMES clang-tidy REQUIRED)
    set(CMAKE_CXX_CLANG_TIDY "${PULSE_CLANG_TIDY_EXE}")
endif()

add_subdirectory(src)

if(PULSE_BUILD_TESTS)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    enable_testing()
    add_subdirectory(tests)
endif()
