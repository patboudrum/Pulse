# pulse_library: the media-library database (SQLite through Qt Sql): schema, migrations and the connection
# wrapper. Qt Core + Sql only (no GUI, no QML), independent of the audio engine and of the UI, so it is
# unit-tested on its own; the scanner (8.2), the queries (8.3, 8.4) and the watcher (8.5) build on it.
# Needs Qt's SQLite driver at run time (plugin "qsqlite": shipped in Fedora's `qt6-qtbase`; Windows:
# `windeployqt`; RPM/Flatpak/installer dependency to note in phase 11.3).
add_library(pulse_library STATIC
    LibraryDatabase.cpp
    LibraryDatabase.h
    LibrarySchema.cpp
    LibrarySchema.h
)
add_library(pulse::library ALIAS pulse_library)

target_include_directories(pulse_library PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_library PUBLIC cxx_std_20)
target_link_libraries(pulse_library PUBLIC Qt6::Core Qt6::Sql)
pulse_enable_warnings(pulse_library)

set_target_properties(pulse_library PROPERTIES AUTOMOC OFF)
