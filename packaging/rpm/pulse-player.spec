# RPM package of PULSE for Fedora (phase 11.3, ADR-0051). Build it with packaging/rpm/build-rpm.sh.
#
# The package is called pulse-player (a package called "pulse" would be taken for PulseAudio); the program and the
# application id stay `pulse` / org.pulseplayer.Pulse. Everything the program needs but Fedora does not package is
# inside the executable (QML, icons, fonts, skins, translations) or in third_party/ (KISS FFT), so the build needs no
# network and no vcpkg: audio decoding is Fedora's FFmpeg (the "free" libraries decode every format PULSE plays).

# Run the unit tests during the build (they use Qt's offscreen platform and private D-Bus sessions).
%bcond_without check

Name:           pulse-player
Version:        1.0.0
Release:        1%{?dist}
Summary:        A modern, skinnable music player

# GPL-3.0-or-later: PULSE. BSD-3-Clause: KISS FFT (third_party/kissfft). OFL-1.1: the Inter and JetBrains Mono fonts.
# ISC AND MIT: the Lucide icons.
License:        GPL-3.0-or-later AND BSD-3-Clause AND OFL-1.1 AND ISC AND MIT
URL:            https://github.com/patboudrum/Pulse
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.24
BuildRequires:  gcc-c++
BuildRequires:  gcc
BuildRequires:  ninja-build
BuildRequires:  pkgconfig
BuildRequires:  qt6-qtbase-devel >= 6.8
BuildRequires:  qt6-qtdeclarative-devel >= 6.8
BuildRequires:  qt6-qttools-devel >= 6.8
# Blur behind the window under KWin (optional at build time: without it the window is opaque).
BuildRequires:  kf6-kwindowsystem-devel
BuildRequires:  pkgconfig(taglib) >= 2.0
BuildRequires:  pkgconfig(libavformat)
BuildRequires:  pkgconfig(libavcodec)
BuildRequires:  pkgconfig(libswresample)
BuildRequires:  pkgconfig(libavutil)
BuildRequires:  zlib-devel
BuildRequires:  miniaudio-devel
BuildRequires:  desktop-file-utils
BuildRequires:  libappstream-glib
BuildRequires:  appstream
%if %{with check}
BuildRequires:  dbus-daemon
BuildRequires:  qt6-qtbase-gui
BuildRequires:  qt6-qtdeclarative
BuildRequires:  qt6-qtsvg
%endif

# The QML modules the interface imports (QtQuick, Controls "Basic", Dialogs, Shapes, Window) and the SVG image plugin
# the icons are drawn through; the SQLite driver of the library is part of qt6-qtbase.
Requires:       qt6-qtdeclarative%{?_isa}
Requires:       qt6-qtsvg%{?_isa}
Requires:       hicolor-icon-theme
Recommends:     qt6-qtwayland%{?_isa}
Recommends:     xdg-desktop-portal

Provides:       bundled(kissfft) = 131.2.0
Provides:       bundled(font(inter)) = 4.1
Provides:       bundled(font(jetbrainsmono)) = 2.304
Provides:       bundled(lucide-icons) = 1.70.0

%description
PULSE is a music player in the spirit of the classic stacked-module players, with a
modern look: translucent glass panels, a smooth gradient spectrum analyzer and skins that
can be swapped on the fly. It plays MP3, FLAC, Ogg Vorbis, Opus, AAC/M4A, WMA, ALAC, WAV
and more without gaps, has a 10-band equalizer, playlists, a media library with instant
search, album art and synchronized lyrics from your own files, and integrates with the
desktop (notification-area icon, MPRIS media controls, media keys, notifications).
Nothing is sent over the network unless you turn the optional lyrics / cover lookup on.

%prep
%autosetup -n %{name}-%{version}

%build
%cmake -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
%if %{with check}
    -DPULSE_BUILD_TESTS=ON \
%else
    -DPULSE_BUILD_TESTS=OFF \
%endif
    -DPULSE_WARNINGS_AS_ERRORS=OFF
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/org.pulseplayer.Pulse.desktop
appstreamcli validate --no-net %{buildroot}%{_datadir}/metainfo/org.pulseplayer.Pulse.metainfo.xml
%if %{with check}
# The 50 000-track load test (label "load") is a benchmark, not a unit test.
export QT_QPA_PLATFORM=offscreen
%ctest -LE load
%endif

%files
%license LICENSE
%doc README.md CHANGELOG.md
%doc docs/USER_GUIDE.md docs/USER_GUIDE.fr.md docs/THIRD_PARTY.md docs/SKINS.md
%{_bindir}/pulse
%{_datadir}/applications/org.pulseplayer.Pulse.desktop
%{_datadir}/icons/hicolor/*/apps/org.pulseplayer.Pulse.png
%{_datadir}/icons/hicolor/scalable/apps/org.pulseplayer.Pulse.svg
%{_datadir}/metainfo/org.pulseplayer.Pulse.metainfo.xml

%changelog
* Wed Dec 02 2026 PULSE maintainers <noreply@users.noreply.github.com> - 1.0.0-1
- First release: user guide, changelog, screenshots in the AppStream metadata.

* Tue Dec 01 2026 PULSE maintainers <noreply@users.noreply.github.com> - 0.1.0-1
- First package of the development build.
