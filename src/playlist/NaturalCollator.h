#pragma once

#include <QCollator>

namespace pulse::playlist {

/// A collator for what the user reads (file names, titles, artists): the user's locale,
/// case-insensitive, numbers compared as numbers ("Track 2" before "Track 10").
///
/// Under the "C" locale (no `LANG`, a bare CI runner, some containers) Qt's own collator ignores
/// numeric mode, so English rules are used instead there: the order stays natural wherever PULSE
/// runs.
[[nodiscard]] QCollator naturalCollator();

} // namespace pulse::playlist
