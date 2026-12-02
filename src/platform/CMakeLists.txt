# pulse_platform: OS integration behind interfaces (window effects, tray, MPRIS, SMTC).
set(PULSE_PLATFORM_SOURCES
    IWindowEffects.h
    MediaSession.cpp
    MediaSession.h
    NullWindowEffects.cpp
    NullWindowEffects.h
    SingleInstance.cpp
    SingleInstance.h
    SmtcBackend.cpp
    SmtcBackend.h
    SmtcSession.cpp
    SmtcSession.h
    WindowEffectsFactory.cpp
    WindowEffectsFactory.h
)

add_library(pulse_platform STATIC ${PULSE_PLATFORM_SOURCES})
add_library(pulse::platform ALIAS pulse_platform)

target_include_directories(pulse_platform PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(pulse_platform PUBLIC cxx_std_20)
# The single-instance check talks over a local socket (QLocalServer: Qt Network).
find_package(Qt6 6.8 REQUIRED COMPONENTS Network)
target_link_libraries(pulse_platform PUBLIC Qt6::Gui Qt6::Network)

if(WIN32)
    target_sources(pulse_platform PRIVATE windows/DwmWindowEffects.cpp windows/DwmWindowEffects.h)
    target_compile_definitions(pulse_platform PRIVATE PULSE_PLATFORM_DWM)
    target_link_libraries(pulse_platform PRIVATE dwmapi shell32)
    # The taskbar / media-flyout identity of the process (ADR-0051).
    target_sources(pulse_platform PRIVATE windows/AppUserModelId.cpp windows/AppUserModelId.h)
    # The media flyout, lock screen and media keys (System Media Transport Controls), through
    # C++/WinRT: header-only (the Windows SDK's `cppwinrt` folder, on the include path of a Visual
    # Studio command prompt), plus WindowsApp.lib for the runtime (ADR-0047).
    target_sources(pulse_platform PRIVATE
        windows/WinrtSmtc.cpp windows/WinrtSmtc.h windows/WinrtSmtcBackend.cpp windows/WinrtSmtcBackend.h)
    target_compile_definitions(pulse_platform PUBLIC PULSE_PLATFORM_SMTC)
    target_link_libraries(pulse_platform PRIVATE WindowsApp)
elseif(UNIX AND NOT APPLE)
    # The notification-area icon (StatusNotifierItem + dbusmenu) is served over Qt D-Bus (ADR-0045).
    find_package(Qt6 6.8 REQUIRED COMPONENTS DBus)
    target_sources(pulse_platform PRIVATE linux/StatusNotifierItem.cpp linux/StatusNotifierItem.h)
    target_compile_definitions(pulse_platform PUBLIC PULSE_PLATFORM_STATUSNOTIFIER)
    # The media controls of the desktop (MPRIS2), also over Qt D-Bus (ADR-0046).
    target_sources(pulse_platform PRIVATE linux/MprisService.cpp linux/MprisService.h)
    # Desktop notifications (org.freedesktop.Notifications), the same way (ADR-0048).
    target_sources(pulse_platform PRIVATE linux/DesktopNotifier.cpp linux/DesktopNotifier.h)
    target_compile_definitions(pulse_platform PUBLIC PULSE_PLATFORM_NOTIFICATIONS)
    target_compile_definitions(pulse_platform PUBLIC PULSE_PLATFORM_MPRIS)
    target_link_libraries(pulse_platform PUBLIC Qt6::DBus)
    # KWin blur needs KF6 KWindowSystem (kf6-kwindowsystem-devel on Fedora). Optional: without it the
    # application still works and uses the opaque fallback look.
    find_package(KF6WindowSystem QUIET)
    if(KF6WindowSystem_FOUND)
        message(STATUS "PULSE: KWin blur backend enabled (KF6WindowSystem ${KF6WindowSystem_VERSION})")
        target_sources(pulse_platform PRIVATE linux/KWinWindowEffects.cpp linux/KWinWindowEffects.h)
        target_compile_definitions(pulse_platform PRIVATE PULSE_PLATFORM_KWINDOWSYSTEM)
        target_link_libraries(pulse_platform PRIVATE KF6::WindowSystem)
    else()
        message(STATUS "PULSE: KF6WindowSystem not found, KWin blur backend disabled (opaque fallback)")
    endif()
endif()

pulse_enable_warnings(pulse_platform)
