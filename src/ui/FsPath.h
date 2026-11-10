#pragma once

#include <QFile>
#include <QString>

#include <filesystem>

namespace pulse::ui {

/// A Qt path as a `std::filesystem::path`, byte-exact on Linux (file names are bytes there, not
/// necessarily UTF-8) and UTF-16 on Windows.
inline std::filesystem::path toFilesystemPath(const QString& path) {
#ifdef Q_OS_WIN
    return std::filesystem::path(path.toStdU16String());
#else
    return std::filesystem::path(QFile::encodeName(path).toStdString());
#endif
}

} // namespace pulse::ui
