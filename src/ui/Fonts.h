#pragma once

#include <QStringList>

namespace pulse::ui {

/// Resource paths of the fonts shipped with the application (Inter, JetBrains Mono; both SIL
/// OFL 1.1).
[[nodiscard]] QStringList bundledFontFiles();

/// Registers the bundled fonts with Qt so that the families named by the theme tokens (`Inter`,
/// `JetBrains Mono`) resolve to them on every platform, installed or not. Call once after the
/// `QGuiApplication` exists and before any text is laid out. Returns the number of files that
/// could not be loaded (0 on success); each failure is logged, and Qt then falls back to the
/// system font.
int registerBundledFonts();

} // namespace pulse::ui
