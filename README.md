# PULSE

A modern, skinnable desktop media player inspired by the classic stacked-module players:
glassmorphism look, smooth gradient spectrum analyzer, graphic equalizer, playlist and media library.

> **Status:** early development (see [`docs/PROGRESS.md`](docs/PROGRESS.md)). PULSE is an original work;
> it does not use any protected asset, name or skin from other players.

- **Platforms:** Windows 11, Linux (primarily Fedora KDE Plasma, Wayland and X11)
- **Stack:** C++20, Qt 6.8+ (Qt Quick / QML), CMake. See [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).
- **UI languages:** French and English
- **Privacy:** everything works offline and nothing is sent anywhere by default, no telemetry. The only network feature, the online lookup of lyrics and covers (Options ▸ Online lookup), is **off until you turn it on** and says what it sends (the track's title / artist / album tags, never a file name); see [ADR-0043](docs/DECISIONS.md).
- **License:** GPL-3.0-or-later (see [`LICENSE`](LICENSE))

## Requirements

| | Linux (Fedora) | Windows 11 |
|---|---|---|
| Compiler | GCC 13+ or Clang 17+ | MSVC 2022 (Visual Studio 17.8+) |
| CMake | 3.24+ | 3.24+ |
| Qt | 6.8+ (`qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qttools-devel`) | 6.8+ (MSVC 2022 64-bit kit) |
| Dependencies | [vcpkg](https://github.com/microsoft/vcpkg) (`VCPKG_ROOT` set; installs miniaudio and KissFFT from `vcpkg.json`) + system FFmpeg ≥ 6.1 and TagLib ≥ 2.0 (see below) | vcpkg (`VCPKG_ROOT` set; also builds FFmpeg and TagLib from `vcpkg.json`) |
| Optional | Ninja, clang-format, clang-tidy | Ninja (bundled with Visual Studio) |
| Optional (blur) | `kf6-kwindowsystem-devel` (KWin background blur) | none (DWM acrylic, Windows 11 22H2+) |

Fedora quick setup:

```sh
sudo dnf install cmake gcc-c++ ninja-build qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtdeclarative qt6-qttools-devel
sudo dnf install kf6-kwindowsystem-devel   # optional: enables the KDE Plasma blur-behind effect
sudo dnf install taglib-devel libavformat-free-devel libavcodec-free-devel libswresample-free-devel libavutil-free-devel zlib-devel
```

Fedora's own `ffmpeg-free` libraries already decode every supported format (checked: Vorbis, Opus, AAC, MP3, FLAC, WMA, ALAC, APE, WavPack).
If [RPM Fusion](https://rpmfusion.org)'s `ffmpeg-libs` is installed instead, use its `ffmpeg-devel` (the two sets of packages conflict). On Debian/Ubuntu: `libavformat-dev libavcodec-dev libswresample-dev libavutil-dev libtag1-dev zlib1g-dev pkg-config`. **TagLib 2 is required** (embedded cover art): Ubuntu 24.04 only ships 1.13, so build TagLib 2.x from source there, as the CI does (`.github/workflows/ci.yml`).

Without KF6 WindowSystem the application still builds and runs, with an opaque (non-blurred) window background.

## Build

The presets use vcpkg for non-Qt dependencies, so `VCPKG_ROOT` must point to a vcpkg checkout
(`git clone https://github.com/microsoft/vcpkg ~/.local/share/vcpkg && ~/.local/share/vcpkg/bootstrap-vcpkg.sh`).
After a change of toolchain, add `--fresh` to the configure command.

```sh
export VCPKG_ROOT=~/.local/share/vcpkg
cmake --preset debug          # configure (build/debug)
cmake --build --preset debug  # build
ctest --preset debug          # run the tests
```

Available presets: `debug`, `release` (default generator) and `ci` (Ninja, Release). On Windows, run the
commands from a "x64 Native Tools Command Prompt for VS 2022" or pass `-DCMAKE_PREFIX_PATH=<Qt kit path>`.

## Windows test build (no toolchain needed)

The **Windows package** GitHub Actions workflow builds PULSE on a Windows runner and publishes a
self-contained folder (Qt, FFmpeg and TagLib DLLs included). Open the repository's *Actions* tab, pick
*Windows package* (*Run workflow* starts one by hand; it also runs on every push to `main`), open a
green run and download the `Pulse-windows-x64` artifact at the bottom of its page (a GitHub login is
needed). It is a zip containing a second zip: unzip both, keep the whole `Pulse` folder together and
run `Pulse\pulse.exe`. The executable is not signed, so Windows SmartScreen may warn: *More info* then
*Run anyway*. The workflow checks that the application starts and stays up, not what it looks like.
If something fails, the failing step publishes its errors as annotations on the run page.

## Run

```sh
./build/debug/src/app/pulse             # start the application
./build/debug/src/app/pulse --version   # print the version
./build/debug/src/app/pulse song.flac ~/Music/Album   # play files and/or folders (folders are scanned recursively)
```

## Code quality

```sh
# Format check (same version as CI: pip install clang-format==23.1.5)
find src tests \( -name '*.cpp' -o -name '*.h' \) | xargs clang-format --dry-run -Werror

# Optional static analysis
cmake --preset debug -DPULSE_ENABLE_CLANG_TIDY=ON
```

Conventions are described in [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md). Commits follow
[Conventional Commits](https://www.conventionalcommits.org/) (`feat(audio): ...`).

## Project documents

- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — stack, structure, modules, data flow, conventions
- [`docs/PROGRESS.md`](docs/PROGRESS.md) — steps/phases checklist, known issues, next action
- [`docs/DECISIONS.md`](docs/DECISIONS.md) — architecture decision records
