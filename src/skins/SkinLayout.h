#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace pulse::skins {

/// How a skin arranges the player module (tier 2 of the skin system, ADR-0034).
///
/// The member initialisers are the built-in look ("Pulse Glass Dark"): a skin without a `layout`
/// block, or with a partial one, keeps them. A layout only moves and resizes things inside the
/// player module: it never changes the window, the stack of modules or the mini-player, and it
/// cannot remove a control the player needs (`display` and `controls` are always there).
struct PlayerLayout {
    /// The four rows of the player, top to bottom. `display` (clock, title, spectrum) and
    /// `controls` (transport buttons and toggles) are always present; `seek` (position bar) and
    /// `levels` (volume and balance) may be left out, which hides them.
    QStringList zones = {QStringLiteral("display"), QStringLiteral("seek"),
                         QStringLiteral("levels"), QStringLiteral("controls")};
    /// Side of the display the digital clock sits on: "left" or "right".
    QString clock = QStringLiteral("left");
    /// Height of the display, in device-independent pixels.
    int displayHeight = 100;
    /// Volume and balance: "side" (one row, balance on the right) or "stacked" (two rows).
    QString volumeBalance = QStringLiteral("side");
    /// Buttons: "split" (transport on the left, toggles on the right, one row) or "stacked"
    /// (transport, then toggles, both centred, two rows).
    QString buttons = QStringLiteral("split");
    /// Space around the rows (left, right and top; the bottom is two thirds of it).
    int margin = 12;

    friend bool operator==(const PlayerLayout&, const PlayerLayout&) = default;
};

/// Limits and names, shared with the documentation and the tests.
inline constexpr int kMinDisplayHeight = 84;
inline constexpr int kMaxDisplayHeight = 160;
inline constexpr int kMinPlayerMargin = 6;
inline constexpr int kMaxPlayerMargin = 24;

/// Reads `layout.player` from the root object of a skin manifest.
///
/// Absent block or absent key = the default. Strict on what is present, like the tokens: a wrong
/// type, an unknown name or a number out of range is an error (the reason goes to @p error and
/// @p layout is left untouched). Unknown keys are ignored (a skin made for a newer PULSE still
/// loads). Never throws.
[[nodiscard]] bool parsePlayerLayout(const QJsonObject& manifest, PlayerLayout& layout,
                                     QString& error);

} // namespace pulse::skins
