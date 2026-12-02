# pulse_skins: skin data model, manifest parsing / validation, safe package reading (folder or
# zipped `.pulseskin`) and the catalog of installed skins. Qt-only, no UI dependency.
# `SkinManager` (src/ui) applies a loaded skin (hot swap).
find_package(ZLIB REQUIRED)

add_library(pulse_skins STATIC
    SkinLayout.cpp
    SkinLayout.h
    SkinLoader.cpp
    SkinLoader.h
    SkinManifest.cpp
    SkinManifest.h
    SkinPackage.cpp
    SkinPackage.h
    SkinPath.h
    ThemeTokens.cpp
    ThemeTokens.h
    ZipArchive.cpp
    ZipArchive.h
)
add_library(pulse::skins ALIAS pulse_skins)

target_include_directories(pulse_skins PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_skins PUBLIC cxx_std_20)
target_link_libraries(pulse_skins PUBLIC Qt6::Core Qt6::Gui PRIVATE ZLIB::ZLIB pulse::core)
pulse_enable_warnings(pulse_skins)
