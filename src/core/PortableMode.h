#pragma once

#include <filesystem>
#include <string>

namespace pulse::core {

/// Name of the marker file that makes a copy of PULSE "portable" (ADR-0051): when a file of this
/// name sits next to the executable, everything the application writes (preferences, library,
/// covers, online cache, user skins) goes to the `data` folder next to it instead of the user's
/// profile, so the folder can be carried on a USB stick or deleted without leaving anything behind.
inline constexpr const char* kPortableMarker = "pulse.portable";

/// Name of the folder, next to the executable, that holds the data of a portable copy.
inline constexpr const char* kPortableDataFolder = "data";

/// The data folder of a portable copy whose executable is in @p exeDir: `<exeDir>/data` when
/// `<exeDir>/pulse.portable` is a file, an empty path otherwise. Nothing is created.
[[nodiscard]] std::filesystem::path portableDataDir(const std::filesystem::path& exeDir);

/// The same for the running executable (the answer is looked up once). Empty = not portable: use
/// the platform's folders.
[[nodiscard]] const std::filesystem::path& portableDataDir();

/// The data folder of the running portable copy as UTF-8 text ("" when not portable), for the Qt
/// side (`QString::fromStdString`).
[[nodiscard]] std::string portableDataDirUtf8();

} // namespace pulse::core
