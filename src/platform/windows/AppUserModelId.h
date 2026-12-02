#pragma once

#include <QString>

namespace pulse::platform {

/// Gives the running process its Windows "AppUserModelID" (ADR-0051): the identity the taskbar
/// groups windows by, and that the media flyout and the notifications show the name and icon of.
/// The Start-menu shortcut of the installer carries the same id, so a pinned button, the running
/// window and the media controls are one application. Call it before the first window is created.
/// Returns false if Windows refused.
bool setAppUserModelId(const QString& id);

} // namespace pulse::platform
