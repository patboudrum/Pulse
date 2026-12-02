#include "core/PortableMode.h"

#include <system_error>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace pulse::core {

namespace {

/// The folder of the running executable, or an empty path when the system will not say.
std::filesystem::path executableDir() {
#if defined(_WIN32)
    std::wstring buffer(260, L'\0');
    for (;;) {
        const DWORD size =
            GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (size == 0) {
            return {};
        }
        if (size < buffer.size()) {
            buffer.resize(size);
            break;
        }
        buffer.resize(buffer.size() * 2); // truncated: the path is longer than the buffer
    }
    return std::filesystem::path(buffer).parent_path();
#else
    std::error_code ec;
    return std::filesystem::read_symlink("/proc/self/exe", ec).parent_path();
#endif
}

} // namespace

std::filesystem::path portableDataDir(const std::filesystem::path& exeDir) {
    if (exeDir.empty()) {
        return {};
    }
    std::error_code ec;
    if (!std::filesystem::is_regular_file(exeDir / kPortableMarker, ec) || ec) {
        return {};
    }
    return exeDir / kPortableDataFolder;
}

const std::filesystem::path& portableDataDir() {
    static const std::filesystem::path dir = portableDataDir(executableDir());
    return dir;
}

std::string portableDataDirUtf8() {
    const std::u8string text = portableDataDir().generic_u8string();
    return {text.begin(), text.end()};
}

} // namespace pulse::core
