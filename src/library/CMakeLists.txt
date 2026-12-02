# pulse_library: the media-library database (SQLite through Qt Sql): schema, migrations and the connection
# wrapper. Qt Core + Sql only (no GUI, no QML), independent of the audio engine and of the UI, so it is
# unit-tested on its own. Phase 8.2 adds the folder scan and its background thread; 8.3 the queries the library
# module shows (artists, albums, tracks); 8.4 the full-text search, the smart views and the play counter; 8.5 the
# folder watcher, the missing / moved files and the duplicate view.
# Needs Qt's SQLite driver at run time (plugin "qsqlite": shipped in Fedora's `qt6-qtbase`; Windows:
# `windeployqt`; RPM/Flatpak/installer dependency to note in phase 11.3).
add_library(pulse_library STATIC
    FolderScan.cpp
    FolderScan.h
    FolderWatcher.cpp
    FolderWatcher.h
    LibraryDatabase.cpp
    LibraryDatabase.h
    LibraryFolders.cpp
    LibraryFolders.h
    LibraryMissing.cpp
    LibraryMissing.h
    LibraryPlays.cpp
    LibraryPlays.h
    LibraryQuery.cpp
    LibraryQuery.h
    LibraryScanner.cpp
    LibraryScanner.h
    LibrarySchema.cpp
    LibrarySchema.h
)
add_library(pulse::library ALIAS pulse_library)

target_include_directories(pulse_library PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_library PUBLIC cxx_std_20)
target_link_libraries(pulse_library PUBLIC Qt6::Core Qt6::Sql)
# Tags (TagLib) and the list of audio extensions: both Qt-free / Core-only, independent of the engine.
target_link_libraries(pulse_library PRIVATE pulse::core pulse::metadata pulse::playlist)
pulse_enable_warnings(pulse_library)

# AUTOMOC (on by default): the scanner's worker is a QObject.
