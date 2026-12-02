#pragma once

#include <QByteArray>
#include <QColor>
#include <QString>
#include <QStringView>

#include <optional>

namespace pulse::skins {

/// Design tokens: every visual constant of the UI (colours, metrics, fonts).
///
/// The member initialisers are the built-in "Pulse Glass Dark" theme, so a default-constructed
/// instance is always a complete, valid theme (last-resort fallback when a skin is invalid).
/// A unit test checks that they stay identical to `skins/pulse-glass-dark/skin.json`.
struct ThemeTokens {
    // --- colours ---
    /// Translucent tint painted over the compositor blur.
    QColor glassTint = QColor(20, 20, 31, 140);
    /// Near-opaque tint used when blur is unavailable or "reduce transparency" is on.
    QColor solidTint = QColor(20, 20, 28, 247);
    QColor border = QColor(255, 255, 255, 31);
    QColor text = QColor(0xe8, 0xe8, 0xf0);
    QColor textMuted = QColor(0xa0, 0xa0, 0xb8);
    QColor hover = QColor(255, 255, 255, 26);
    QColor pressed = QColor(255, 255, 255, 46);
    QColor danger = QColor(0xec, 0x5a, 0x5f);
    QColor focusRing = QColor(0x8b, 0x5c, 0xf6);
    QColor accent = QColor(0x8b, 0x5c, 0xf6);
    /// Spectrum analyser gradient (bottom → top).
    QColor spectrumStart = QColor(0x8b, 0x5c, 0xf6);
    QColor spectrumEnd = QColor(0x22, 0xd3, 0xee);
    /// Elevation shadow of floating modules (see `shadowBlur`, `shadowOffsetY`).
    QColor shadowColor = QColor(0, 0, 0, 115);
    /// Recessed areas inside a module (clock display, slider wells, playlist): drawn over the
    /// glass.
    QColor insetTint = QColor(0, 0, 0, 71);

    // --- metrics (device-independent pixels, milliseconds) ---
    int cornerRadius = 12;
    int titleBarHeight = 32;
    int resizeGrip = 6;
    int animationMs = 150;
    int shadowBlur = 24;
    int shadowOffsetY = 8;

    // --- fonts ---
    QString fontFamily = QStringLiteral("Inter");
    QString fontFamilyDigital = QStringLiteral("JetBrains Mono");

    friend bool operator==(const ThemeTokens&, const ThemeTokens&) = default;
};

/// Outcome of parsing a skin/theme document.
struct ParsedTheme {
    /// Display name of the theme (`name` in the document), empty if absent.
    QString name;
    /// Resolved tokens; keys missing from the document keep their built-in default value.
    ThemeTokens tokens;
    /// Empty on success, otherwise a human-readable reason (the tokens are then the defaults).
    QString error;

    [[nodiscard]] bool ok() const { return error.isEmpty(); }
};

/// Supported value of `schemaVersion`.
inline constexpr int kThemeSchemaVersion = 1;

/// Parses and validates a theme document (JSON, see `skins/pulse-glass-dark/skin.json`).
///
/// Strict on what is present (wrong type, malformed colour, out-of-range metric → error) and
/// lenient on what is absent (missing token → default) and on unknown keys (ignored, forward
/// compatible). Never throws; on error `tokens` is left at the defaults so callers can still use
/// the result.
[[nodiscard]] ParsedTheme parseTheme(const QByteArray& json);

/// Parses `#RGB`, `#RRGGBB` or `#RRGGBBAA` (CSS order: alpha last). Anything else → nullopt.
[[nodiscard]] std::optional<QColor> parseColor(QStringView text);

/// WCAG 2 contrast ratio (1 … 21) between @p foreground and @p background. A translucent colour
/// is first laid over @p backdrop (opaque; black by default), @p foreground over the result for
/// @p background.
[[nodiscard]] double contrastRatio(const QColor& foreground, const QColor& background,
                                   const QColor& backdrop = Qt::black);

} // namespace pulse::skins
