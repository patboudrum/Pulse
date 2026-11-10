#include "platform/windows/DwmWindowEffects.h"

#include <QOperatingSystemVersion>
#include <QWindow>

// clang-format off
#include <windows.h>
#include <dwmapi.h>
// clang-format on

// These attributes are missing from older Windows SDKs.
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWA_SYSTEMBACKDROP_TYPE
#define DWMWA_SYSTEMBACKDROP_TYPE 38
#endif

namespace pulse::platform {

namespace {

constexpr int kBuildSystemBackdrop = 22621; // Windows 11 22H2
constexpr int kBackdropNone = 1;            // DWMSBT_NONE
constexpr int kBackdropAcrylic = 3;         // DWMSBT_TRANSIENTWINDOW
constexpr int kCornerRound = 2;             // DWMWCP_ROUND

} // namespace

QString DwmWindowEffects::backendName() const {
    return QStringLiteral("dwm (acrylic)");
}

bool DwmWindowEffects::isBlurAvailable() const {
    return QOperatingSystemVersion::current().microVersion() >= kBuildSystemBackdrop;
}

bool DwmWindowEffects::setBlurBehind(QWindow* window, bool enabled, const QRegion& /*region*/) {
    if (window == nullptr || !isBlurAvailable()) {
        return false;
    }
    auto* const hwnd = reinterpret_cast<HWND>(window->winId());

    // Extend the frame into the whole client area so the backdrop shows through transparent pixels.
    const MARGINS margins{-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(hwnd, &margins);

    const int corner = kCornerRound;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));

    const int backdrop = enabled ? kBackdropAcrylic : kBackdropNone;
    const HRESULT result =
        DwmSetWindowAttribute(hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &backdrop, sizeof(backdrop));
    return enabled && SUCCEEDED(result);
}

} // namespace pulse::platform
