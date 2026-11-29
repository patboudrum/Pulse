# pulse_online: what is asked of the online services (lyrics: LRCLIB; covers: MusicBrainz + Cover Art Archive), what
# comes back, and a disk cache of the answers. Qt Core + Network, no QML. The only part of the application that talks
# to the network; it does so only when a controller of src/ui, told by the user's preferences, asks it to
# (docs/DECISIONS.md, ADR-0043).
find_package(Qt6 6.8 REQUIRED COMPONENTS Network)

add_library(pulse_online STATIC
    OnlineCache.cpp
    OnlineCache.h
    OnlineClient.cpp
    OnlineClient.h
    OnlineLookup.cpp
    OnlineLookup.h
)
add_library(pulse::online ALIAS pulse_online)

target_include_directories(pulse_online PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_online PUBLIC cxx_std_20)
target_link_libraries(pulse_online PUBLIC Qt6::Core Qt6::Network pulse::lyrics)
target_link_libraries(pulse_online PRIVATE pulse::core)
pulse_enable_warnings(pulse_online)
