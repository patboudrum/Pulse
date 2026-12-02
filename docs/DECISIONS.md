# PULSE — Decision log (ADR)

Short records of technical decisions. Newest at the bottom.

## ADR-0001 — Technology: Qt 6 / QML + C++20
- **Date:** step 0.1. **Status:** accepted (chosen by the product owner).
- **Why:** native KWin blur on KDE (X11 + Wayland) through KF6 KWindowSystem, GPU-rendered 60 fps spectrum
  without a web bridge, mature audio/OS integration, Qt-based KDE Flatpak runtime.
- **Consequences:** more C++ effort than a web stack; LGPL dynamic linking; FFmpeg codec availability on
  Fedora/Flatpak to be verified in phase 2.2. Minimum Qt version: 6.8 LTS.

## ADR-0002 — Window strategy
- **Date:** step 0.1. **Status:** accepted.
- Wayland forbids clients from positioning their windows, so the default is a **single docked window** with
  internal snappable modules. Detached windows are offered only on Windows and X11/XWayland.

## ADR-0003 — Skin system: hybrid (tokens + assets, then JSON layout), no executable code
- **Date:** step 0.2. **Status:** accepted.
- QML can run arbitrary JavaScript and read local files, so skins are **data only** (JSON, SVG/PNG, fonts).
  Tier 1 = tokens + assets + schema validation + fallback; tier 2 = optional JSON layout.
  `.wsz` import is a possible post-1.0 bonus, never shipped with the app.

## ADR-0004 — Project license: GPL-3.0-or-later
- **Date:** step 0.3. **Status:** accepted.
- Compatible with all planned LGPL dependencies (Qt, FFmpeg, TagLib, KF6).

## ADR-0005 — Application ID: `org.pulseplayer.Pulse` (provisional)
- **Date:** step 0.3. **Status:** provisional; confirm before packaging (step 11).

## ADR-0006 — Dependencies and tests kept minimal in phase 1.1
- **Date:** phase 1.1. **Status:** accepted.
- No `vcpkg.json` yet: Qt is the only dependency. The manifest is added in phase 2.1 with the first
  non-Qt library (miniaudio / FFmpeg / KissFFT), and Windows CI will then use the vcpkg toolchain.
- **QtTest** is used instead of Catch2 (no extra dependency, integrates with CTest).
- clang-format is enforced in CI with a pinned version (`pip install clang-format==23.1.5`) to avoid
  formatting drift between machines; clang-tidy is opt-in (`PULSE_ENABLE_CLANG_TIDY`).
- `PULSE_WARNINGS_AS_ERRORS` is OFF by default for contributors' ad-hoc builds and ON in every preset.

## ADR-0007 — Glass window: platform interface + UI view-model, opaque fallback
- **Date:** phase 1.2. **Status:** accepted (KWin and DWM backends still to be validated on real targets).
- Blur is requested through `pulse::platform::IWindowEffects` (backends: KWin via KF6 KWindowSystem,
  Windows 11 DWM acrylic, null). The UI sees it only through `pulse::ui::WindowChrome` (`blurActive`).
- **Fallback:** blur unavailable (no KF6 at build time, non-KWin compositor, Windows < 22H2) or option
  "reduce transparency" → near-opaque tint instead of the translucent glass tint. The window is always
  `color: transparent` and the rounded `GlassPanel` paints the background.
- **KF6 WindowSystem is an optional build dependency** (`find_package(... QUIET)`): the project builds and
  runs without it, which keeps contributor setup and CI simple. Fedora: `kf6-kwindowsystem-devel`.
- The blur region is a rounded-rectangle region (rebuilt on resize / maximize) so the blur follows the corners.
- Window move/resize use the native `QWindow::startSystemMove/startSystemResize` (works on Wayland and X11,
  keeps Windows Snap behaviour). Resize grips are 6 px invisible `MouseArea`s inside the window.
- QML files are kept **flat** in `qml/` (one module `Pulse`) so they see each other and the `Theme`
  singleton without extra imports. C++ view-models live in the separate static QML module `Pulse.Ui`.
- Qt policy `QTP0001` is set to NEW (default `:/qt/qml/` prefix).
- No drop shadow yet: Wayland clients cannot rely on server-side shadows for frameless windows;
  decided in ADR-0008 (no window shadow).

## ADR-0008 — Design tokens: JSON document → `ThemeTokens` → `Theme` QML singleton
- **Date:** phase 1.3. **Status:** accepted (document format provisional until phase 7.1).
- The default theme is the document `skins/pulse-glass-dark/skin.json` (`schemaVersion` 1, `name`, `tokens`
  with `colors` / `metrics` / `fonts`), embedded in the Pulse.Ui module. It is parsed by `pulse::skins::parseTheme`.
  Phase 7.1 extends the same file into the full skin manifest (author, version, license, assets).
- Validation is **strict on what is present** (type, colour syntax, numeric range → whole document rejected,
  previous theme kept) and **lenient on absent/unknown keys** (default / ignored: forward compatible).
- `ThemeTokens` member initialisers duplicate the Glass Dark values as a last-resort fallback; a unit test
  asserts they equal the JSON, so the two cannot drift apart.
- The `Theme` singleton is C++ (not a `.qml` singleton) so a hot swap is a single `tokensChanged` signal and the
  values are typed and unit-testable. QML files `import Pulse.Ui` to reach it.
- Colours use CSS order `#RRGGBBAA` (alpha last), unlike Qt's `#AARRGGBB`, because skin authors expect CSS.
- **No drop shadow around the window** (resolves the phase 1.2 TODO): a margin would waste hit area, break
  maximize/snap geometry and the blur region. Elevation shadows (`shadowColor`, `shadowBlur`, `shadowOffsetY`)
  are tokens meant for the *inner modules* (step 6).
- Fonts: tokens only name the families (`Inter`, `JetBrains Mono`); Qt falls back to the system font if absent.
  The font files are embedded since phase 3.2 (ADR-0017).

## ADR-0009 — i18n: English source strings + `pulse_fr.ts`, runtime switch
- **Date:** phase 1.3. **Status:** accepted.
- Source strings are English, so English needs no `.ts`/`.qm` (avoids an always-empty file); French is
  `resources/translations/pulse_fr.ts`. Adding a language = new `.ts` + entry in `LanguageManager::availableLanguages()`.
- Language choice is `system | en | fr`; "system" follows `QLocale::uiLanguages()` in order, unsupported → English.
  The choice is switched live (`QQmlEngine::retranslate()`). Persisted since phase 1.4 (ADR-0010).
- Translations are compiled by `qt_add_translations` (needs `Qt6LinguistTools`: Fedora `qt6-qttools-devel`)
  and embedded under `:/i18n`. Plural forms will use `qsTr("%n track(s)", "", n)`.

## ADR-0010 — Preferences: `QSettings` INI behind a typed, validated `Settings` object
- **Date:** phase 1.4. **Status:** accepted.
- One module `src/settings/` (`pulse::settings::Settings`, QML singleton in the module `Pulse.Settings`). INI format
  (human-readable, hand-editable) at `QSettings::UserScope`: `~/.config/PULSE/pulse.ini` (Linux), `%APPDATA%\PULSE\pulse.ini`
  (Windows). Portable mode (file next to the executable) is left to phase 11.3.
- Every value is validated on read and on write; missing or malformed → default + warning, never a crash. Validation covers
  *shape* only (a skin id is a plain identifier, never a path, so it cannot traverse out of the skins directory);
  existence of a language / skin is checked by the module that uses it.
- Written immediately (`sync()`) on each change: no "save on exit" step to lose on a crash. A write failure (read-only
  location) is logged once and the value stays in memory for the session.
- A file QSettings cannot parse is moved to `pulse.ini.bad` and a fresh file is started, because QSettings otherwise
  refuses to overwrite it and saving would silently stop forever.
- The INI section `general` is avoided: QSettings maps it to the root group. A `schemaVersion` key is written to allow
  future migrations.
- Wiring stays in the application layer (`main.cpp` + QML bindings); libraries never read the file themselves.
  `LanguageManager` stays preference-agnostic: `main` restores `settings.language()` and forwards `languageChanged`.

## ADR-0011 — Audio engine: miniaudio device + decoder thread + lock-free ring buffer
- **Date:** phase 2.1. **Status:** accepted.
- **Output:** miniaudio (single header, public domain / MIT-0), obtained through `vcpkg.json` (`find_path`, compiled once in
  `pulse_miniaudio`, without the project warning flags). It talks to PulseAudio/PipeWire-Pulse/ALSA on Linux and WASAPI on
  Windows. The module `src/audio/` (`pulse_audio`) is **Qt-free**; `src/ui/PlayerController` is the only bridge to QML.
- **Decoding** sits behind `IDecoder` (always stereo float32 at the device rate). Phase 2.1 uses miniaudio's built-in
  WAV / FLAC / MP3 decoders; phase 2.2 adds an FFmpeg implementation (Ogg/Opus/AAC/…) behind the same interface.
- **Threads:** the control (UI) thread calls the engine; one decoder thread per loaded file fills an SPSC ring buffer
  (~1.4 s); the device callback only reads it, applies volume / balance and never allocates or locks.
- **Seek protocol:** UI publishes a target and bumps `seekRequested`; the decoder seeks, then asks the callback (the ring's only
  reader) to discard the buffer and re-base the position; `seekCompleted` is set afterwards. The callback is silent while the two
  counters differ, and `positionSeconds()` already reports the target. Hence no stale audio and no lock.
- **Click-free:** play / pause / seek ramp a 10 ms envelope; volume and balance are ramped across each callback buffer.
  Pausing drops ~10 ms of audio (the fade-out is consumed), which is inaudible.
- **Device stays open** while a file is loaded (silent when paused / stopped): the callback services seek flushes.
  Closing it on pause (power saving) is a possible later refinement.
- **Volume** is linear 0..1; **balance** attenuates only the opposite channel (classic player behaviour). A perceptual volume
  curve is a UI decision for phase 3.3.
- Tests use miniaudio's `null` backend (`EngineOptions::useNullBackend`), so CI needs no sound card. Setting
  `PULSE_TEST_REAL_AUDIO=1` runs the same tests on the real default device.
- **vcpkg:** presets use `$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake`. No `builtin-baseline` yet: pin it in phase 11.2
  (reproducible builds) once the packaging workflow exists.

## ADR-0012 — Decoding and tags: FFmpeg (first) + miniaudio (fallback) + TagLib
- **Date:** phase 2.2. **Status:** accepted (Windows/vcpkg path written but not yet built: validate in 11.2).
- **Libraries:** FFmpeg (libavformat/libavcodec/libswresample/libavutil) decodes everything; TagLib reads tags and audio
  properties. Both are LGPL and dynamically linked. **Linux uses the distribution's development packages** (pkg-config:
  FFmpeg ≥ 6.1, TagLib ≥ 2.0 (corrected in phase 11: `complexProperties` is new in TagLib 2; Ubuntu 24.04 only has 1.13, so CI builds TagLib 2 from source); no codec is shipped by us), **Windows uses vcpkg**
  (`vcpkg.json`, `"platform": "windows"`, FFmpeg limited to `avcodec avformat swresample`, no GPL/nonfree). Targets
  `pulse::ffmpeg` / `pulse::taglib` are defined in `cmake/PulseThirdParty.cmake`.
- **Fedora/Flatpak check (ADR-0001 follow-up):** Fedora's `libavcodec-free` 8.1 contains the native decoders for Vorbis, Opus,
  AAC, MP3, FLAC, WMA v2, ALAC, APE, WavPack, so RPM Fusion is not required. Flatpak (KDE runtime + the
  `org.freedesktop.Platform.ffmpeg-full` extension) is to be verified in phase 11.3.
- **Order:** `openDecoder()` tries FFmpeg for every file and falls back to miniaudio's WAV/FLAC/MP3 decoders only if FFmpeg
  cannot open it. Output is always stereo float32 at the device rate (swresample does down/up-mixing and resampling).
- **Safety of untrusted files:** only regular, non-empty, readable files are opened; FFmpeg is given `file:<path>` with
  `protocol_whitelist=file`, so a name like `http://…` or a playlist-like container can never start a network request;
  non-audio streams (cover art, video) are discarded; at most 200 consecutive undecodable packets are tolerated, then the
  stream ends. The first frame is decoded at open time, so a file with a valid header but no decodable data is refused.
  Tests cover truncated and bit-flipped files of every format and pass under ASan + UBSan.
- **Errors:** `LoadError` (`NotFound`, `Unreadable`, `Unsupported`, `NoAudio`, `DeviceUnavailable`) is produced below the UI;
  `PlayerController` maps it to a translated message.
- **Seeking:** container timestamps are unreliable right after a seek for some formats (Ogg, ASF), so positions are measured
  relative to the first frame decoded sequentially and the surplus after the seek point is dropped. Mid-file seeks are accurate
  to ≈ 25 ms (Ogg) / ≈ 60 ms (WMA), exact for FLAC/MP3/Opus/AAC-in-test. **Seeking to 0 reopens the file**, which is exact and
  identical to a first playback (stop, repeat).
- **Known imprecision (settled in 2.3, see ADR-0013):** start/end padding is left to FFmpeg, except for MP4/M4A (end cut at
  the declared length) and Opus (announced duration without the pre-skip).
- **Tags:** `pulse_metadata` is a separate Qt-free module (the library scanner, step 8, reuses it). Audio properties use TagLib's
  `Fast` read style (header/Xing based). Album artist and disc number come from the normalised property map (`ALBUMARTIST`,
  `DISCNUMBER`); a leading integer is parsed from values like `3/12`.

## ADR-0013 — Play queue and gapless playback
- **Date:** phase 2.3. **Status:** accepted.
- **Queue = pure logic, separate from audio.** `pulse_playback` / `PlayQueue` (Qt-free) works on indices of a list owned by the
  caller: a playing order (identity or random permutation), a cursor, repeat off/all/one. Natural end vs. user "next" differ
  only for repeat-one. Shuffle plays each track once per cycle, "previous" walks back through the order, a new cycle never
  starts with the track that ended the previous one. `peekNext` never changes the outcome of `next`. `advanceTo` follows a
  track the engine is already committed to without losing the history (`select` starts a new cycle instead).
- **Who prepares what.** `PlayerController` owns the list and the queue; after every change that could alter "what follows"
  (track change, shuffle/repeat, enqueue, seek, stop) it calls `AudioEngine::prepareNext`. Opening the next file happens on the
  UI thread (a few ms, while ≥ 1 s of audio is buffered) so that errors are known synchronously.
- **Gapless in the engine** (details in ARCHITECTURE §5): same ring buffer, `TrackBoundary` markers consumed by the callback,
  `currentSerial` to tell the controller which track is heard. Decoded-ahead means the engine may commit to the next track up to
  ~1.4 s before it is heard; the protocol makes every later command (seek, stop, replace) well defined in that window.
- **Why wait before ending (`kSealMs` = 50 ms).** Deciding "nothing follows" as soon as the decoder reaches the end of the file
  made every track shorter than the ring non-gapless (found by the first tests). Waiting until the ring is nearly drained costs
  nothing and also lets a paused player keep its options open.
- **Padding / trimming.** FFmpeg already trims what the container declares: MP3 (LAME/Xing), Opus (pre-skip, end granule), FLAC
  and Vorbis come out exact; the decoded frame counts of our fixtures equal those of the `ffmpeg` CLI. Two corrections only:
  MP4/M4A is cut at the container's declared length (FFmpeg leaves the end padding, +21 ms in the fixture), and the announced
  Opus duration excludes the pre-skip. We do **not** cap other formats: their duration can be an estimate (MP3 without a
  header) and capping would cut real audio. Vorbis (−3 ms) and WMA (−25 ms) are short in the files themselves.
  *Not verified on real iTunes/Apple-encoded files (no sample available).*
- **Unplayable tracks.** Moving forward (next / end of track) skips files that cannot be opened (each failure is logged and the
  last one shown), at most one pass over the queue; if nothing is playable the queue and playback stay as they were.
- **Not done here:** crossfade (optional in the product vision, no phase assigned yet; it would need a second decoder mixed in
  the callback), "play next" insertion into the queue (playlist, step 5), persistence of shuffle / repeat (5.3). (Output-device
  change while playing: done in 2.4, ADR-0014.)

## ADR-0014 — Output device selection and live switching
- **Date:** phase 2.4. **Status:** accepted.
- **Device ids are text, compared never parsed.** miniaudio's `ma_device_id` is an opaque, backend-specific union. We publish
  it as `"<backend>:<hex of its bytes without trailing zeros>"` (`pulse:616c73…`, `wasapi:…`, `null:`). That string is what the
  preferences store (`audio/outputDevice`, empty = system default). To open a device the engine enumerates, finds the entry whose
  text equals the requested id and uses *that* entry's `ma_device_id`: a hand-edited preference can never reach a backend as raw
  bytes, and an id saved under another backend (profile copied between machines) simply matches nothing. Names are display-only
  (not unique, change with the language of the sound server). Verified on PipeWire/PulseAudio: ids are stable across calls.
- **A missing device is not an error and not forgotten.** At start-up, if the saved device cannot be opened the engine plays on
  the system default (`outputFallback()`), and `main` does *not* overwrite the preference: the DAC is used again as soon as it is
  back. Only an explicit choice is persisted — the controller has a dedicated `outputDeviceChosen` signal for that, distinct from
  `outputDeviceChanged` (which also fires for automatic fallbacks).
- **Switching = suspend, reopen the device, resume.** The new device may run at another sample rate, and decoders resample to the
  device rate at open time, so the pipeline is rebuilt rather than patched: (1) close the old device (no callback runs from now
  on), (2) join the decoder thread and note *the track being heard* (`currentSerial`; inside the ≤ 1.4 s window where the decoder
  is already on the successor that is the *previous* decoder) with its position and play state, (3) open and start the new
  device, (4) reopen that file at the new rate under the **same serial**, seek to the position (the normal seek protocol), restore
  the state. The controller's bookkeeping (`m_here`) therefore stays valid; the prepared next track is dropped with the old
  pipeline and the controller prepares it again. Audible effect: one short interruption (tens of ms to a few hundred).
- **Failure leaves music playing.** If the requested device cannot be opened the previous one (else the system default) is
  reopened and playback resumes; `DeviceResult::ok` is false. If the file cannot be reopened on the new device (deleted meanwhile)
  the device switch still succeeds with `mediaLost`; the controller then reloads through the normal path, which reports the real
  reason. If no device can be opened at all the engine is "not ready" until a later `setOutputDevice` succeeds.
- **Sequential, not make-before-break.** Opening the new device while the old one still runs would avoid the gap but fails on
  backends that cannot open two streams on one device (ALSA `hw:` without dmix), and the sample rate is only known after opening.
  The gap is accepted.
- **Lost device.** `outputLost()` is a poll of `ma_device_get_state` (no notification callback, no extra shared state); the
  controller checks it in `refresh()` — i.e. at 30 Hz while playing — and answers with `setOutputDevice("")`, at most once per 2 s
  so that a dying device cannot cause a busy loop. **Not verified with a real unplug** (no way to do it in this environment).
- **Testing.** The null backend lists one device and runs at a fixed rate, so enumeration, start-up fallback, switching while
  playing/paused/stopped, rollback, garbage ids and `mediaLost` are tested on it (`test_outputdevice`). The rate-dependent part is
  tested on a manual engine (`changeManualSampleRate` = the same suspend/resume without a device), sample-checking that the
  resumed output is the same ramp from the same position, including the join window. `PULSE_TEST_REAL_AUDIO=1` additionally
  enumerates and switches across the machine's real outputs.


## ADR-0015 — Spectrum analysis stream
- **Date:** phase 2.5. **Status:** accepted.
- **KissFFT** (BSD-3-Clause, vcpkg, float build) rather than a hand-written FFT or FFTW (GPL): small, portable, already chosen
  in phase 0.3. Real FFT, `fftSize` 256–16384 (default 2048 = 43 ms at 48 kHz).
- **Tap before the gains, after the decoder.** The spectrum must not move when the user turns the volume or the balance, and
  must show the EQ once it exists (4.1 inserts its biquads before the tap). The pause / seek fade envelope is not seen either;
  the pause is instead handled by feeding silence once the tap runs dry (the bars then fall at the configured speed).
- **A dedicated thread, not the UI thread.** The FFT itself is cheap (≈ 8 µs per 2048-point step with 64 bars, i.e. < 0.1 % of
  a core at 100 steps/s) but the sample copying, windowing and dB conversion should never compete with QML rendering, and the
  architecture asked for a separate analysis stage. The UI only copies ~600 floats under a mutex per frame; the mutex is never
  taken by the audio callback.
- **Nothing runs unless shown.** The tap is off, the thread asleep and the QML timer stopped until a view sets
  `Spectrum.enabled` *and* the sound plays (or the bars are still falling). This is what makes a minimised window cost ~0 %.
- **Configurable, not yet persisted.** FFT size, bar count, frequency range and smoothing are properties; bar count / range
  belong to the skin (3.4, 7.x) and the rest to the options dialog, so persistence comes with them. Values are sanitized, never
  rejected (power of two, ranges, NaN → defaults).
- **Peak-hold and gradients are drawing concerns (3.4).** The data layer provides instant rise and a configurable fall only.
- **Known limits.** The tap is taken at the callback, i.e. the output-device latency (tens of ms) ahead of what is heard;
  not compensated. After a device switch, at most one old-rate window can show up for a moment (the tap is cleared as soon as
  the analysis thread sees the new rate). A mono mix feeds the FFT: no per-channel spectrum or stereo scope yet.


## ADR-0016 — Icons and the player module layout
- **Date:** phase 3.1. **Status:** accepted.
- **Lucide** (ISC; `minus`, `square`, `x` derive from Feather, MIT — both texts are in `resources/icons/lucide/LICENSE`) rather
  than Phosphor: one consistent 2 px stroke style, plain SVG files, and the ones we need are tiny. Files are copied **unmodified**
  from release 1.70.0 into `resources/icons/lucide/` (adding an icon = dropping its `.svg` there; CMake globs the folder).
- **Tinting by an image provider, not by shaders.** Lucide strokes with `currentColor`. `IconProvider` (`image://pulse-icons/
  <name>?color=<rrggbb>`) substitutes the colour in the SVG text and rasterises it at the requested size × device-pixel ratio:
  sharp on HiDPI, any theme colour from one file, and testable without a window (`renderIcon`). The alternative, `MultiEffect`
  colourisation of a white bitmap, needs a GPU effect per icon and cannot be unit-tested. A skin may later ship its own SVGs
  the same way. The provider accepts only `[a-z0-9-]+` names, so a skin- or user-supplied string can never walk out of the folder.
- **No link to Qt6Svg.** The SVG is decoded by `QImageReader` through Qt's `qsvg` image-format plugin (loaded at run time),
  so no `-devel` package is needed to build. The plugin **must be deployed** with the app (Windows: `windeployqt` does it;
  Flatpak/RPM: `qt6-qtsvg` dependency — to record in 11.3). `test_iconprovider` fails if it is missing.
- **One `IconButton` for the title bar and the player**, replacing `WindowButton` (glyphs drawn with rectangles): hover / pressed /
  focus ring / "on" state / disabled look in one place. Icon-only buttons carry an `Accessible.name`; visual tooltips come with
  the menus (3.5).
- **The player module is a fixed three-zone layout** (display · seek · controls) whose zones have their final size from 3.1,
  so 3.2-3.4 fill them without moving anything. Buttons are Previous / Play / Pause / Stop / Next / Eject + Shuffle / Repeat
  toggles. *Play* and *Pause* are separate, as in Winamp; *Pause* toggles (pause / resume). Each reflects the engine state
  (accent colour = Play while playing, Pause while paused). Buttons are disabled when they could do nothing (no queue, no next).
- **EQ / PL / ML toggles are not in 3.1**: they open modules that do not exist yet (4.2, 5.1, 8.3, managed by 6.1); a button
  that does nothing would be a misleading placeholder.


## ADR-0017 — Player display, bundled fonts
- **Date:** phase 3.2. **Status:** accepted.
- **Fonts are embedded, not installed.** Inter 4.1 (Regular, SemiBold) and JetBrains Mono 2.304 (Medium, Bold), both **SIL OFL 1.1**,
  which allows bundling and embedding in an application provided the licence text travels with the fonts and the fonts are not
  sold on their own: each family's `OFL.txt` sits next to its files in `resources/fonts/`. Static instances rather than the variable
  fonts (≈ 0.4 MB each, no variable-axis surprises across Qt versions / platforms). They are registered by `registerBundledFonts()`
  right after the `QGuiApplication` is created, so the tokens' family names resolve identically on Windows and Linux. Only the
  weights the UI uses are shipped; adding one = dropping the `.ttf` in `resources/fonts/<family>/` (CMake globs the folder).
- **JetBrains Mono for the clock**: monospaced digits, so the counter never jitters (`test_fonts` checks equal advances). The clock shrinks (`HorizontalFit`) for `1:02:03` rather than growing the module.
- **Clock rules (`DisplayFormat::clock`).** Elapsed time is *truncated* (never ahead of the sound), remaining time is *rounded up*
  (a 3:24.4 track starts at `-03:25` and ends on `-00:00`), minutes are always two digits, hours appear only from 1 h, and an unknown
  length shows `--:--` in remaining mode. Bad input (NaN, negative, infinite) never breaks the text.
- **Elapsed / remaining is a persisted preference** (`display/showRemainingTime`), toggled by clicking the clock (also Enter / Space
  when focused — it is a real button for accessibility), as in Winamp.
- **Marquee only when needed, only while playing.** A title that fits does not move. A longer one scrolls with a pause at the start of
  each lap, and the animation is *paused* (not just hidden) when the player is not playing or the window is minimised: the
  "≈ 0 % when paused / minimised" requirement.
- **Numbers in C++, words in QML.** Locale-independent number formatting (`44.1`, always a dot) is unit-tested in `DisplayFormat`;
  `kbps` / `Mono` / `Stereo` stay `qsTr` strings so they follow the language switch.

## ADR-0018 — Sliders: seek, volume, balance
- **Date:** phase 3.3. **Status:** accepted.
- **One component, `PulseSlider`**, for the three sliders: a stateless view (`value` is bound by the parent) that *reports* what the
  user does through `moved` (every change) and `committed` (the gesture is over). Pointer (press / drag, followed outside the bar),
  keyboard (arrows, PageUp/Down, Home/End), wheel (volume / balance only), double-click reset and screen-reader increase /
  decrease actions are in one place. Plain Qt Quick, no Qt Quick Controls (not otherwise used; the look comes from the theme tokens).
- **Seek on release.** The seek bar acts on `committed`: a seek per mouse move would flush the decoder dozens of times a second.
  While the handle is held, the clock previews the target time (`DigitalClock.position`). Keys seek at once (±5 s, PageUp/Down ±30 s).
  The wheel is ignored over the seek bar so that a stray scroll never jumps in the track.
- **Volume curve: gain = knob².** Closes the question left open by ADR-0011. A linear knob puts nearly all the audible change in its
  first tenth; the square (0.5 → −12 dB, 0.1 → −40 dB, 0 → silence) makes equal steps sound roughly equal, costs nothing in the audio
  callback (the mapping is in `PlayerController::gainForVolume`, the engine still takes a linear gain) and is unit-tested. The *knob*
  position is what `PlayerController.volume` exposes and what is persisted, so a future curve change does not need a settings migration
  as long as the knob keeps its meaning.
- **Balance** keeps the engine's behaviour (only the opposite channel is attenuated). The slider snaps to the centre within 3 % of the
  span, a double-click resets it to 0 and the filled part of the track starts at the middle.
- **Layout: a row of its own.** Volume and balance do not fit beside the transport buttons at the minimum window width (360 px), so the
  module is display · seek · *levels* · transport. Values are read out as text (`80%`, `C` / `L 25` / `R 25`) so that the two sliders
  are not told apart by position alone.
- **Persistence** (`audio/volume`, `audio/balance`; default volume 0.8, balance 0). Restored at start-up in `main`, written through
  `Settings`, which holds the two values in memory and writes the file **400 ms after the last change** (and at exit). Writing at every
  step of a drag was rejected, and `QSettings` cannot be left to defer it: it syncs by itself after each `setValue`. Out-of-range numbers
  from a hand-edited file are clamped; anything not a number falls back to the default.
- **Tests:** unit tests for the curve, the settings (clamping, deferral, hand-edited file) and — new — a `qmltestrunner` suite for
  `PulseSlider` (`tests/qml`, stub `Pulse.Ui`; skipped with a notice if the runner is not installed).

## ADR-0019 — Spectrum display
- **Date:** phase 3.4. **Status:** accepted.
- **One scene-graph node, per-vertex colours — not a `Repeater` of rectangles, not a shader.** `SpectrumView` (C++ `QQuickItem`) fills one
  `QSGGeometryNode` with `QSGVertexColorMaterial`: bars, gradient and peak caps in a single draw call, no texture, no off-screen pass, no
  `qsb` shader to compile (which would add `qt6-qtshadertools` to the build). Geometry is built by pure functions (`SpectrumGeometry`:
  `buildBars`, `buildScope`, `PeakHold`) that know nothing of Qt Quick, so bar edges, gradient, caps and limits are unit-tested.
- **The gradient belongs to the display, not to the bar** (as on Winamp): a quiet bar is all `spectrumStart`, a loud one runs up to
  `spectrumEnd` (the two skin tokens that existed since 1.3). Bar edges are rounded to device pixels, so widths stay constant and sharp
  while they move; a silent bar keeps a 1 px baseline so that the display never looks broken at rest.
- **Peak-hold caps** (drawing concern, ADR-0015): a cap jumps with its bar, stays 0.4 s, then falls with gravity until it meets the bar.
  They advance with the render loop's own frame times (no timer); a frame is requested only while data changes or a cap still falls, so a
  stopped player is idle. Frame time is capped (a window hidden for an hour does not drop the caps in one go).
- **Oscilloscope** is the same feed's waveform as a 1.5 px ribbon (colour: centre → extremes), reduced to one point per pixel column keeping the
  loudest sample of each group, so a spike is never lost.
- **Modes: bars → oscilloscope → off**, advanced by a click (or Enter / Space) on the visualization, as in Winamp; persisted as
  `display/visualization` (0 / 1 / 2). *Off* really switches the analysis off (`Spectrum.enabled`), as does a hidden or minimised window.
- **The view reads its `source` in C++** (`source: Spectrum`) when it paints, instead of QML binding `bands` and `waveform`: no per-frame
  binding evaluation or list conversion on the UI thread. The plain `bands` / `waveform` properties remain for tests.
- **Layout:** the display grows from 76 to 100 px to give the spectrum ≈ 40 px under the title and info lines; the window stays 520 × 600.
- **Not done on purpose:** per-channel (stereo) spectra and scope — the feed is a mono mix (ADR-0015); bar count / range / peak behaviour
  as user options — they come with the skin (7.x) and the options dialog.

## ADR-0020 — Menus, shortcuts and the action layer
- **Date:** phase 3.5. **Status:** accepted.
- **One definition per command.** `PlayerActions` (an invisible `Item`) holds every command as a `PulseAction` (a Qt Quick Controls `Action`
  that also prints its shortcut and has a state-free `label`). The menus, the window-wide shortcuts, the tooltips and the shortcut help
  dialog all read these actions, so a label, a key or an "enabled" rule exists once. What only the window can do (file dialogs, quit,
  minimise…) is a signal that `Main.qml` answers. The help dialog is *generated* from the actions: it cannot go stale.
- **Qt Quick Controls "Basic", themed by us — not the platform style, not native menus.** Imported explicitly (`QtQuick.Controls.Basic`), so
  the look never depends on the desktop's Controls style, and menus are in-window popups drawn from the theme tokens (glass-dark on every
  platform; native menus would ignore the skin and Wayland/frameless windows make them unreliable). Cost: the plugin must be deployed
  with the app (`windeployqt` finds it; RPM/Flatpak: `qt6-qtdeclarative`, to record in 11.3).
- **A menu bar of its own row, under the title bar.** In French the five titles need ≈ 310 px, the title bar's buttons ≈ 130 px, the narrowest
  window is 360 px: they cannot share a line. The row also gives hover-switching between menus and Alt+letter mnemonics for free (`MenuBar`).
  It costs 26 px of height (the window stays 520 × 600).
- **Winamp's keys where there is one:** `Z X C V B` previous / play / pause / stop / next, `S` shuffle, `R` repeat (cycles off → all → one),
  `←` `→` seek 5 s, `↑` `↓` volume 5 %, plus `M` mute, `Ctrl+O` open, `Ctrl+Shift+O` add, `Ctrl+T` remaining time, `Ctrl+M` minimise,
  `F11` maximise, `F1` shortcuts, `Ctrl+Q` quit. Media keys and system-wide shortcuts are 10.4.
- **Shortcuts versus focused widgets.** A `Shortcut` wins over `Keys.onPressed`, so the arrows would seek *instead of* moving a focused
  slider. `PulseSlider` accepts `Keys.onShortcutOverride` for the keys it uses: a focused slider keeps its keys, everywhere else they are
  the shortcuts. While a menu or dialog is open the bare-key actions are disabled (`suspended`): arrow navigation in a menu must not seek.
  Both are covered by `tst_playeractions.qml`.
- **Mute is a controller state, not a volume of 0.** `PlayerController.muted` sends gain 0 to the engine and leaves the knob alone; moving
  the knob while muted is remembered and heard on unmute. Not persisted: the application always starts audible. The volume read-out says "Mute".
- **Radio entries are not `checkable`.** Language / audio output / visualization show their state from a binding (`marked`); a `checkable`
  item flips its own `checked` on click, behind the binding's back, and would disagree with the model if the change were refused.
- **Dropped on purpose:** "Always on top" (KWin on Wayland ignores the hint; changing window flags at run time recreates the window and would
  lose the blur) and the show / hide entries of EQ / playlist / library (no such modules yet: a dead item would mislead — `TODO(phase 6.1)`).

## ADR-0021 — Equaliser DSP
- **Date:** phase 4.1. **Status:** accepted.
- **Ten RBJ peaking biquads in series + a preamp**, centres 60 / 170 / 310 / 600 / 1k / 3k / 6k / 12k / 14k / 16k Hz (the layout of the
  brief). Own code, no library: ~200 lines, Qt-free, and the response is also needed analytically for the curve of 4.2.
- **Q follows the band spacing, not one value.** Each band is as wide as the distance to its neighbours (half the octaves between the bands
  on both sides; the end bands use their one neighbour): Q 0.9 → 7. With a single Q (1.41, one octave) the closely-spaced top bands
  (12 / 14 / 16 kHz) stack to +26 dB when raised by 12 dB; with spacing-derived Q the worst case "everything at +12" is ≈ +21 dB
  (near 620 Hz) and top-three ≈ +18 dB. Side effect: the 14 and 16 kHz bands are narrow (0.2 oct). Regression-tested.
- **Placement: right after the ring read, before the analysis tap, volume and balance.** The display must show the equalised sound (ADR-0015)
  and the knob must not change the equalisation. Preamp first, then the bands, so a boost can be pre-compensated.
- **Smoothness over speed.** Gain changes are ramped at 400 dB/s (12 dB in 30 ms) with coefficients refreshed every 32 frames; on/off is a
  20 ms cross-fade between processed and untouched signal. Dragging a slider or loading a preset therefore does not click, and "off" is
  bit-exact. Cost ≈ 0.55 % of a core with ten bands running.
- **Double precision state and coefficients** (TDF2): the 60 Hz band at 48 kHz is where single-precision biquads get noisy. A NaN/inf in the
  input clears the state instead of poisoning the filters for good; denormals are flushed.
- **Cross-thread transfer by atomics + version, no lock** (like the rest of the engine, ADR-0011). A read torn across a version bump is
  corrected at the next one. The sample rate travels the same way, so the device-open path need not stop the callback.
- **±20 dB engine limit, ±12 dB default UI range** (brief: "−12/+12, or ±20 configurable"). The engine clamps, never rejects.
- **Not done on purpose:** no limiter / clipping protection (the preamp is the tool; AUTO/limiter decided in 4.2–4.3), no persistence and
  no controller/QML API (4.2 owns the UI and its settings), no linear-phase mode.

## ADR-0022 — Equaliser UI: AUTO, curve, layout, persistence
- **Date:** phase 4.2. **Status:** accepted.
- **AUTO = automatic preamp, not Winamp's per-track preset.** Winamp's AUTO loads a preset by file / genre; that needs presets (4.3) and a
  library (step 8), and leaves the clipping problem noted in 4.1 open. Here AUTO sets the preamp to minus the loudest boost of the bands
  (`EqualizerController::peakBoostDb`, searched on 400 log-spaced points, 20 Hz - 20 kHz), so a sine at the worst frequency leaves no louder than it
  came in. The preamp slider is then disabled and shows the computed value; the user's own preamp is kept and comes back when AUTO is off.
  Not a limiter (broadband peaks can still exceed it) and bounded by the engine's -20 dB: all ten bands at +12 dB (+21 dB) are 1 dB short.
  The per-track meaning can be added next to it with the presets (4.3) if wanted.
- **The curve is the bands' response without the preamp, laid out like the sliders.** Drawn from `Equalizer::responseDb` (the audio path's own
  coefficients). Preamp left out: with it (tried first) the curve slid away from the handles by the preamp, and with AUTO it was crushed against
  the bottom. X is *slider space*, not a frequency axis: the sliders are evenly spaced while their centres (60 ... 16k) are not, so each sample is
  placed by the log-frequency step of its segment (`EqualizerController.curve`, 8 samples per band, -0.5 to 9.5 band columns). The curve then
  passes where the handles are. It sits behind the sliders (same dB scale), which saves a strip of height. Qt Quick Shapes, curve renderer
  (anti-aliased), no Canvas.
- **Controller keeps the user's doubles.** The engine takes floats; reading 3.1 dB back from them gives 3.0999999. `EqualizerController` stores
  gains as doubles rounded to 0.1 dB (and limited to +/-12, `rangeDb`), and converts once when it sends them to the engine.
- **`changed()` is the one signal to persist from; `restore()` sets everything with one engine message** (start-up). `main` copies between the
  controller and `Settings::EqualizerState` - `pulse_ui` does not link `pulse_settings`, and `Settings` does not know the engine.
- **Persistence:** `equalizer/enabled`, `auto`, `preamp`, `band0` ... `band9` (one key each, readable by hand) written once a drag settles (the
  timer of the volume), one disk write for the thirteen. Bad values fall back individually; the stored range is the engine's +/-20, so a later
  wider UI range needs no migration. `equalizer/visible` (module shown, default yes) is written immediately.
- **PulseSlider gets `vertical`** instead of a second component: same keys, wheel, snap, reset and screen-reader behaviour for free (the
  vertical keys are the same arrows: up / right raise). Value grows upwards.
- **Module placement for now:** stacked under the player, a toggle in the player (button + View ▸ Equalizer + Alt+G, Winamp's key); the window is
  taller by the module's height while it is shown. All of this is replaced by the module manager of 6.1-6.3 (`TODO(phase 6.1)`).
- **Sliders stay live while the equaliser is off** (the gains are kept for switching on again); the picture is dimmed instead. 0.5 dB by key
  and wheel, 3 dB by page, double-click resets a slider to 0, a drag snaps to 0 within 0.7 dB.
- **Not done on purpose:** PRESETS button (done in 4.3, ADR-0023), a configurable +/-20 range (no options dialog yet; the
  engine already allows it), shade / detach (6.x), an animation when the module appears.

## ADR-0023 — Equaliser presets: built-in and user
- **Date:** phase 4.3. **Status:** accepted.
- **A preset is a preamp and ten gains under a name, nothing more.** ON and AUTO belong to the user, not to a preset: loading "Rock" keeps
  AUTO as it was (so AUTO computes the headroom of the preset's own bands). The preamp saved is the user's, never AUTO's computed one.
- **Choosing a preset switches the equaliser on.** Picking "Rock" and hearing nothing because ON was off would read as a bug; a preset is a
  request to hear it. (Winamp leaves ON alone; this is the one place we differ on purpose.) "Flat" does it too.
- **Twelve built-in presets, written for PULSE** (Flat, Rock, Pop, Jazz, Classical, Dance, Hip-Hop, Acoustic, Bass boost, Treble boost, Vocal,
  Loudness), not copied from another player's table. Moderate on purpose: at most +8 dB, top bands (12-16 kHz) at most +6 because they add up
  (ADR-0021). Tested: each fits the +/-12 sliders and AUTO has room (preamp within -12 dB). **The values were chosen on paper and measured,
  not judged by ear.** Edit `kBuiltIn` in `src/settings/EqualizerPresets.cpp` to taste.
- **Built-in presets have a stable id; their names live in QML.** `EqualizerController` only knows `"rock"`; `EqualizerModule.qml` maps ids to
  `qsTr` names, so a language change retranslates them like the rest of the interface (the project rule: words stay in QML). A test checks
  that every id has a name.
- **User presets: one JSON file next to the preferences** (`eq-presets.json`, `{version, presets:[{name, preamp, bands[10]}]}`), not keys in
  `pulse.ini`: a list of named items with free-form names is awkward in INI, and the file is easy to read, edit by hand, copy or share.
  `UserPresetStore` (`src/settings/`, Qt Core only) writes it whole through `QSaveFile` (atomic) at each change; a handful of presets, changed
  by hand, so no debounce. Never trusted: a malformed entry is dropped, a corrupt file becomes `*.bad` and the list starts empty (same policy as
  `pulse.ini`). Names are cleaned (whitespace collapsed, control characters dropped, 40 characters, no half surrogate pair), unique ignoring
  case (saving over "my rock" replaces "My Rock" under the new spelling), at most 200. A failed write rolls the list back and says so.
- **Built-in and user names live in separate lists**, so a user preset may be called "Rock" (no reserved-name rules, which would need the
  translated names in C++).
- **The preset in use is deduced, not stored.** `currentBuiltInPreset` / `currentUserPreset` say which preset the gains equal right now (to
  0.1 dB); touch a slider and it becomes "Custom". It is not persisted: it follows from the gains. The last preset applied or saved wins
  when several are identical, so saving "My rock" straight after "Rock" shows "My rock".
- **UI:** PRESETS button -> menu (built-ins, then *My presets*, *Save current as...* -> dialog, *Delete preset*). The read-out moved to its
  own line below the buttons (it showed "Pres..." in French at the minimum width) and now says "Preset: X" / "Preset: Custom" at rest (the
  "double-click to reset" hint is gone). While the menu or the dialog is open the window's bare-key shortcuts are suspended (typing a name
  must not skip tracks).
- **Not done on purpose:** per-track presets / Winamp's AUTO (needs the library, step 8), import / export of presets or `.eqf` files, renaming
  (save under the new name and delete the old), a confirmation before deleting, a preset menu in the main menu bar, presets above +/-12 dB
  (a hand-edited file may hold up to +/-20; the interface clamps them to +/-12 when applied).

## ADR-0024 — Playlist module (5.1): who owns the list, editing the queue, selection, drag and drop
- **Date:** phase 5.1. **Status:** accepted.
- **The list stays in `PlayerController`** (`QStringList m_tracks` next to the `PlayQueue`): the controller already keeps the engine's prepared
  next track, the serials of the track being heard and the playing order in step with the list, and every edit has to update all of that in one
  place. A separate `src/playlist/` library that owned the list would have to be told about each change by the controller anyway. `src/playlist/`
  is therefore *not* created in 5.1; it comes back with 5.3 only if the M3U/PLS import-export wants a Qt-free home.
- **The view-model is `PlaylistModel`** (`src/ui/`, QML singleton **`Playlist`**, `QML_NAMED_ELEMENT(Playlist)` — with `QML_ELEMENT` it would be
  exposed as `PlaylistModel` and the QML would silently not find `Playlist`). It holds no paths: it follows the controller through four
  signals (`tracksReset`, `tracksInserted`, `tracksRemoved`, `tracksReordered`, raised *before* `queueChanged`), adds the **selection** (a flag
  per row, so it follows its rows through removals, insertions and moves with no bookkeeping in the view) and the tags of the rows that are
  displayed (read the first time `data()` asks, then cached; see the known problems).
- **Two primitives edit the queue, nothing else:** `removeTracks(rows)` and `reorderTracks(permutation)` (`permutation[newRow] = oldRow`). A
  single drag, a multi-row drag and, in 5.3, a sort are all one permutation. `PlayQueue::remove` / `reorder` renumber the playing order
  (shuffle included: the order is *relabelled*, not rebuilt, so the history and what comes next are kept).
- **Removing the loaded track does not stop it.** It plays on until it ends or is stopped (what Winamp, foobar2000 and VLC do); the queue
  remembers *where* it was (`PlayQueue::currentRemoved()`: the cursor stands on the track that slid into its place), so "next" and the end of
  the track lead to what followed it, and "previous" to what preceded it. `currentIndex` is -1 meanwhile and no row is highlighted. The tracks
  the engine has prepared or remembers are kept as `TrackRef`s with `index = -1` and their path (also covers the last 1.4 s of a track,
  when the engine is already committed to a successor that was then removed). Toggling shuffle while such a track plays forgets the place
  (the next track is then the first of the new order): accepted.
- **Selection model:** click selects one, Ctrl+click toggles, Shift+click selects the range from the last plain / Ctrl click (Ctrl+Shift adds it),
  Ctrl+A, Esc, arrows / Home / End / PgUp / PgDn (Shift extends), Enter plays, Delete removes, double-click plays. The keys the list uses
  (including the arrows, which are also the window's volume shortcuts) are claimed while it has the focus (`Keys.onShortcutOverride`).
- **Drag and drop is handled by the list, not by the rows:** one `DragHandler` + `TapHandler`s on the `ListView`, with `interactive: false`
  (a pointer drag moves rows; the wheel — a `WheelHandler` — and the scroll bar scroll). Handlers inside a delegate would be destroyed when the
  row scrolls out of view during a drag. Pressing a row that is not selected drags that row alone; the selected rows keep their order at the
  drop point; the slot is the line nearest to the pointer; the list scrolls by itself near its top/bottom edge.
- **`TapHandler` does not report the modifiers** of a click and `doubleTapped` never fired under the test runner, so there is one `TapHandler`
  per Ctrl/Shift combination (`acceptedModifiers`) and the double-click is timed in QML with `Qt.styleHints.mouseDoubleClickInterval`.
- **The playlist is a stacked module** like the equaliser: `Settings.playlistVisible` (`playlist/visible`, shown by default), View ▸ Playlist,
  Alt+E (Winamp's), a button next to the equaliser's; the window grows by its height. TODO(phase 6.1): the module manager takes this over.
- **Plurals:** "1 track" / "%1 tracks" as two plain strings, not Qt's `%n`: the source language (English) has no catalogue to resolve `(s)`.
- **Not done on purpose (5.2 / 5.3 / later):** adding files, drops from the system, the command line (5.2); M3U/PLS, sort, total time,
  persistence of the list, shuffle/repeat persistence (5.3); context menu; undo; moving rows with the keyboard (Alt+arrows); a "missing file"
  mark; the album/artist columns (library, step 8).

## ADR-0025 — Adding files and folders (5.2): one expansion routine, three doors
- **Date:** phase 5.2. **Status:** accepted.
- **`src/playlist/` exists after all** (ADR-0024 left it for 5.3): `pulse_playlist`, Qt Core only, holds `expandPaths` (files and folders →
  an ordered list of files), `hasAudioExtension` and `urlsFromArguments`. It is testable without the audio engine or QML and 5.3's M3U/PLS
  joins it. The *queue* stays in `PlayerController` (ADR-0024).
- **Three doors, one routine.** The file dialogs, a drop from the file manager and the command line all end in
  `PlayerController::openMedia(urls)` (replace the queue, play the first) or `addMedia(urls)` (append; an idle player — nothing loaded —
  starts with the first track added, otherwise what plays is left alone). Both expand folders with `expandPaths`.
- **Folder order:** the files of a folder first, then its sub-folders one after the other, each level in natural, case-insensitive order
  (`QCollator`, numeric mode: "2" before "10"). Chosen over interleaving files and folders by name: `Artist/` with loose files and `Album`
  folders reads the way people lay music out. Hidden entries are skipped; symbolic links are followed (a `~/Music/link` to another disk is
  common) with a set of canonical folder paths guarding against loops; limits: 20 000 files, 32 levels (`ScanLimits`), after which the
  scan stops and `errorString` says so (a dropped `/` must not freeze the window for good).
- **Explicit files are respected, drops are filtered.** A file the user names (dialog, command line) is queued whatever its extension — the
  decoder has the last word, and FFmpeg reads more than our list. A *drop* (`audioOnly = true`) leaves out files without an audio extension
  (covers, `.txt`), because a drag from a folder view carries everything that was selected. Folders are always filtered by extension.
- **Not local = not opened:** non-`file:` URLs are ignored (`No audio file was found…`); streams are not in the plan.
- **The scan runs on the UI thread.** Fine for a folder of a few thousand files on a local disk; a huge or network folder blocks the window for
  the length of the scan (no tag is read during it: tags stay lazy, ADR-0024). Moving it to a worker comes with the library scanner (8.x).
- **UI:** the playlist header has an *Add* button with a two-entry menu (Files…, Folder…); `PlaylistModule` only emits
  `addFilesRequested` / `addFolderRequested`, `Main.qml` owns the dialogs (same split as `PlayerModule.openRequested`). File menu: Open files…
  (Ctrl+O), Add files… (Ctrl+Shift+O), Open folder… (Ctrl+Shift+F), Add folder… (Ctrl+Shift+D). `MediaDropArea` covers the window and shows a
  frame while a drag with URLs is over it; a drop **appends** (it never replaces what the user has built).
- **Command line:** `pulse [files…]` — relative paths from the current directory, `file:` URLs accepted, folders expanded, playback starts.
  There is no `--enqueue`: with no single-instance mechanism yet a second launch is a second window. `TODO(phase 10.4)`: the second launch hands
  its arguments to the running instance.
- **Not done on purpose:** dropping *at a position* in the list (a drop always appends), dropping onto the playlist to replace it, a progress
  indicator for long scans, "recent folders", remembering the last dialog folder across runs, `http(s)` URLs, `.m3u` files given as arguments
  (done in 5.3, ADR-0026).

## ADR-0026 — Playlist files, sort, total time, persistence (5.3)
- **Date:** phase 5.3. **Status:** accepted.
- **Playlist files live in `src/playlist/PlaylistFile.{h,cpp}`** (Qt Core only, next to `MediaFiles`): M3U, M3U8 and PLS, read and written.
  Reading is *parsing*, never *checking*: `readPlaylist` returns the paths as written (relative ones resolved against the playlist's folder,
  `file:` URLs decoded, `http://`-like entries counted as `ignored`) and does not look at the disk. Whoever imports decides what to do with
  what is missing; whoever restores the session must keep it (see persistence). Text is UTF-8 (BOM allowed) when it is valid UTF-8 and
  Latin-1 otherwise (old Windows `.m3u` files); a Windows-style relative path (`Album\01.mp3`: backslash and no slash) gets its separators
  fixed. A file over 64 MB is refused, a list over 200 000 entries is cut (`truncated`).
- **Writing:** always UTF-8 (`.m3u` too: no ANSI code page to guess), `#EXTINF:<seconds>,<title>` when a title or a length is known, PLS with
  `FileN` / `TitleN` / `LengthN` / `NumberOfEntries` / `Version=2`. A track *below* the playlist's folder is written relative to it, any other as
  an absolute path, so an album folder and its `.m3u8` can be moved together without the list of the whole library turning into `../../..`.
  Replaced atomically (`QSaveFile`). A path with a line break in it cannot be one line: it is left out and counted (`omitted`), reported to the user.
- **Import goes through `expandPaths`**, so the three doors of ADR-0025 (dialogs, drop, command line) open playlists with no new code path:
  a playlist file in the paths is replaced, in place, by the *existing files* it lists (kept in its order, repeats included, no audio-extension
  filter: it is an explicit choice). Missing files, streams, folders and playlists-inside-playlists are counted in `skippedInPlaylists` and
  the controller says so in `errorString` ("N playlist entries were skipped…"). Playlists are not followed recursively. A folder scan does not
  pick up the `.m3u` lying in it. The Open/Add dialogs list playlists with the audio files; saving is File ▸ Save playlist… (Ctrl+S) and List ▸
  Save playlist…, a `FileDialog` in `Main.qml` with `.m3u8` as the default.
- **Export lives on `PlaylistModel::save(url)`**: it already holds the titles and lengths shown in the list (reading the missing ones), and hands
  them with the paths to `PlayerController::savePlaylist`, which writes and owns the error message like `openMedia` does.
- **Sort is a permutation, like a drag** (`reorderTracks`): the loaded track stays loaded, the selection moves with its rows, the playing order is
  relabelled. Keys: *Title* (the text shown, "Artist – Title", so effectively artist then title), *File name*, *Path*, *Duration* (unknown last);
  natural, case-insensitive (`QCollator`, same rule as the folder scan), stable. Plus *Reverse* and *Randomize* (one-off shuffle of the list,
  not the play mode). The whole list is sorted, not the selection. Sorting by title or duration reads the tags of the rows not read yet on the
  UI thread (a moment on a long list).
- **Total time** (`totalSeconds`, `totalComplete`): a repeating 10 ms timer in `PlaylistModel` reads the tags of the rows nobody has asked for
  yet, 5 ms at a time, on the UI thread (there is still no reader thread: the library scanner of step 8 will bring one). The total is kept
  by `loadInfo` itself and recomputed when rows go; the footer shows "Total 48:12", with a trailing "+" while the reading is not finished.
  A track whose length is unknown adds nothing. It sits in a **footer line under the rows** (count or "n of m selected" on the left, total on the
  right): in French at the minimum width the header (title, Add, List, Remove) left no room for it. The module is 20 px taller.
- **The list is persisted as `playlist.m3u8` next to `pulse.ini`** (`PlaylistPersistence`, `src/ui/`): paths only (no tags, so it is cheap and
  the file is a normal playlist the user can open elsewhere), rewritten 800 ms after the last edit and once more when the object is destroyed,
  only if something changed. It is put back at start-up with `PlayerController::restoreTracks`: **nothing is loaded or played**, Play starts at the
  top. Files that are gone are kept in the list (an unmounted disk must not wipe the playlist at the next save); they fail, and are skipped,
  when their turn comes. An unreadable file is an empty list. A command-line argument still *replaces* the list, and so rewrites the file.
- **Shuffle and repeat are persisted** in `pulse.ini` (`playlist/shuffle`, `playlist/repeat` 0..2) through `Settings`, wired in `main` like the
  volume. The *order* of a shuffle cycle is not.
- **Not done on purpose:** remembering the track that was playing and the position in it (the queue would have to be selected without being
  loaded); extended M3U fields (`#EXTALB`, `#PLAYLIST:`…) and relative-vs-absolute as a user option; sorting only the selection; descending
  variants of each sort key (Reverse follows any sort); several named playlists; a "Clear" command (Select all + Remove does it); streams.

## ADR-0027 — Module header, show / hide / shade (6.1)
- **Date:** phase 6.1. **Status:** accepted.
- **One strip per stacked module** (`qml/ModuleHeader.qml`, 26 px: a 22 px bar): the module's name in small capitals, a **shade** button (chevron: roll
  up / roll down) and a **hide** button (×). A double-click on the strip, left of the buttons, shades too (the handler covers the name area only:
  a handler on the whole strip also receives the taps of the buttons, and two quick clicks on two buttons added up to a "double-click"; found by a
  test). Shaded, the module *is* the strip, drawn as a bar of its own; rolled out, the strip sits above the panel with no background.
- **The strip owns nothing.** `EqualizerModule` and `PlaylistModule` get `shaded` from `Main.qml` and answer `shadeToggled` / `closeRequested`
  (Main writes `Settings`), like they already do with `addFilesRequested`. A module's `implicitHeight` is its strip, plus the panel unless
  shaded, so the window only has to add up the heights of the visible modules.
- **Persistence**: `equalizer/shaded` and `playlist/shaded` in `pulse.ini`, next to `…/visible`; independent of it (a hidden module keeps
  its state; View ▸ Equalizer shows it again as it was). Both default to rolled out. These flags are plain `Settings` properties for now:
  **6.3 moves visibility, shading, size and position into one saved layout** (the keys will be migrated then).
- **Commands**: the header buttons, View ▸ *Roll up the equalizer* / *Roll up the playlist* (checkable, disabled while the module is hidden), the
  existing Alt+E / Alt+G / View entries / player buttons for show / hide. No shortcut for shading (both strips are focusable buttons;
  Winamp's own keys are not worth a global shortcut that may clash with a desktop's).
- **The player is neither hidden nor shaded**: it holds the transport. Its compact form is the mini-player of 6.3. The library (8.3) will
  get a strip, an entry in View and a flag like the others.
- **Window height**: the window grows or shrinks by the module's height change at the bottom edge; `minimumHeight` is no longer a binding
  but set by `Main.qml` in the same handler (**first** when shrinking, **last** when growing). With a binding, Qt raises the window to the new minimum
  *before* our handler, and the handler then added the difference a second time (the window ended up 178 px too tall; seen on an
  offscreen capture of the new shade code; the older show / hide code had the same shape and probably the same flaw, not reproduced). Maximized windows are left alone.
- **Not done on purpose:** an animation of the roll-up (the window cannot follow a 150 ms height animation without resizing at every frame,
  which Wayland compositors handle badly; the content changes in one step), a title in the shaded strip (track count, EQ preset), drag to
  reorder the modules (6.2), "shade" of the player.

## ADR-0028 — Moving and snapping the modules: reorder inside the one window (6.2)
- **Date:** phase 6.2. **Status:** accepted.
- **What "move + snap + groups" means here.** ADR-0002 makes the single docked window the default (Wayland forbids a client to
  place its windows), so in that mode the modules cannot be dragged to any point: they **snap into slots of the stack**, and the stack
  *is* the group (the window moves as one, by the title bar). Free-floating windows that stick to each other's edges and to the screen's,
  and move together, belong to the **detached mode (Windows / X11 only)**, which is phase 6.3; building their geometry now would be
  code without a user. Not done here, on purpose.
- **Drag the strip.** The name area of a module's `ModuleHeader` has a `DragHandler` (`moveStarted` / `moveDelta(dy)` / `moveFinished`,
  forwarded by each module like `shadeToggled`). `dy` is measured on the scene, not in the strip: the module moves under the pointer and
  a translation in its own coordinates would drift. Buttons are not part of the handler; a plain click or the double-click (shade) are not drags.
  The player stays on top: it holds the transport (ADR-0027).
- **`ModuleDock.qml`** holds the logic, with no picture: `order`, `heights` (a hidden module counts for 0), `yOf(id)`, `begin` / `drag` / `end`,
  and `reordered(newOrder)` at the drop. While dragging, the dragged module follows the pointer (kept inside the stack) and the others
  **make room at once** for the slot it would take; a drop settles it there (120 ms slide). Nothing is written before the drop.
- **The rule for the slot:** a neighbour is passed when the dragged edge **that leads** (top going up, bottom going down) crosses the neighbour's
  middle, judged on the positions before the drag. The first idea, "middle against middle", made it impossible for a tall module (the playlist)
  to go above a short one (the equalizer): its middle can never rise above its own half-height (found by a test). Judging on positions
  before the drag also makes the rule one-sided: no flip-flopping around the line.
- **Persistence:** `layout/moduleOrder` in `pulse.ini`, `Settings.moduleOrder`. Always valid: unknown / repeated ids dropped, missing ones appended in the
  default order (a hand-edited file cannot lose a module). The total height does not change with the order, so the window is not resized.
  6.3 moves it into the saved layout with visibility and shading.
- **Not done on purpose / known:** no keyboard way to move a module (the strip's buttons are focusable, the drag is pointer-only: to do
  with the accessibility pass, 11.2, e.g. Alt+↑/↓ on the strip); no "reset the order" command; the slide ignores a future "reduce animations"
  option (11.x); the library, lyrics… modules join the order by adding their id to `Settings::defaultModuleOrder()`.

## ADR-0029 — Mini-player, saved layout, window placement (6.3)
- **Date:** phase 6.3. **Status:** accepted.
- **6.3 is split.** The detached mode (free windows that snap to each other and to the screen edges, move as groups; Windows and X11 only,
  ADR-0002 / 0028) is **phase 6.4**: it is a second window system (modules re-parented into their own windows, a hand-made drag with
  snapping, group moves) and does not fit the "≤ 10 files per phase" rule together with what follows. 6.3 holds what works in the one window
  on every platform.
- **Mini-player = same window, other content** (`qml/MiniPlayer.qml`), not a second window: the audio, the settings and the shortcuts stay
  where they are. It has the clock (click: elapsed / remaining), the scrolling title, restore / minimize / close, the transport, a seek bar and a
  volume slider; no menu bar (the shortcuts all work; View ▸ Mini player or the title-bar button comes back). The strip moves the window; a
  double-click on it goes back. The height is fixed (72 px: minimum = maximum height), the width is free (340 px minimum).
  In mini mode the spectrum analysis is off (`PlayerModule.windowShown` follows the item's own visibility), and the show / hide / shade
  commands of the modules are disabled (so the module heights cannot change behind the strip).
- **`Settings.layoutMode`** (`layout/mode`, "stacked" or "mini", anything else = stacked) is the whole mode state, a string so that 6.4 can
  add "detached" without a second flag. Shortcut Ctrl+Shift+M, View ▸ Mini player (checkable), a `minimize-2` button in the title bar.
- **One saved layout:** `layout/equalizerVisible|Shaded`, `layout/playlistVisible|Shaded`, `layout/moduleOrder`, `layout/mode`. The old
  keys (`equalizer/visible`…) are read when the new one is absent and removed when it is first written.
- **Window placement** (`WindowMemory`, `settings::resolvePlacement`, section `[window_<mode>]`): one placement per mode, position **relative to
  the screen** (name + offset) so that a rearranged desktop or a monitor that comes back elsewhere keeps the window with its screen; a screen
  that is gone sends the window to the middle of the primary one; the window is always pulled back inside the available area (title bar
  reachable). Written 400 ms after the last move or resize and at exit; never while maximized / minimized. **Wayland:** the size only.
- **Not done on purpose / known:** the maximized state is not remembered; no animation between the modes (the window changes size at once);
  no context menu in the mini-player; the mini-player has no spectrum; a window maximized when going mini is un-maximized and resized in the
  same breath (compositor round-trip not checked on KWin).


## ADR-0030 — Detached windows: hand-made moves, snapping, groups (6.4)
- **Date:** phase 6.4. **Status:** accepted.
- **A third layout mode, `"detached"`** (`Settings.layoutMode`, View ▸ *Separate windows*): the player keeps the main window (title bar, menu bar,
  display, transport); the equalizer and the playlist each get a **window of their own**. Only where a program may place its windows: the action is
  enabled when `WindowMemory.positioning` is true (Windows, X11, XWayland), and a `"detached"` setting read on Wayland falls back to `"stacked"`
  (ADR-0002). The mini-player is still reached from either layout and goes back to the one it came from (`PlayerActions.fullMode`).
- **The modules are moved, not duplicated.** `DetachedWindow.qml` is a frameless glass window (own `WindowChrome`, so own blur) with a panel; a
  `Binding` re-parents the module item into it while the window is `shown` and restores its parent when it hides. The module keeps its state, its
  popups and its shortcuts (the actions stay in the player's window: Qt matches a window shortcut for the window *and its transient children*,
  checked with a small program and two windows). The windows are transient children of the player (`transientParent`): they do not count for
  "last window closed", stay with it when it is minimized, and have no taskbar entry of their own.
- **Moves are made by hand** (`WindowGroup`, QML singleton, `src/ui`) instead of `startSystemMove()`, which cannot snap or carry other windows.
  `beginMove(id, alone)` notes the cursor and the windows' rectangles; `updateMove()` / `moveTo(cursor)` places every window of the group at *start +
  (cursor − start cursor) + snap*, always from the start (no drift, a lagging window catches up). The pointer is read with `QCursor::pos()` while the
  strip's `DragHandler` (`ModuleHeader.free`: any direction) / the title bar's report that it moved. The player's window moves the same way.
- **Docked = touching.** There is no stored group: `settings::dockedGroup` (pure, `src/settings/WindowSnap`) takes the windows whose edges touch (≤ 1 px)
  and share some length of that edge, transitively. Dragging any window of such a group moves them all; **Shift** while pressing the strip moves
  *only that window*, which then leaves the group (it is no longer touching). So grouping needs no state, survives a restart and a hand-edited file.
- **Snapping** (`settings::snapOffset`, pure): within 14 px, per axis, the nearest edge wins and an edge already in place beats any other: outer edge
  to outer edge of a window that shares some of the other axis (a window far below is no attraction); same-side edges (tops, left edges…) line up only
  for windows that are already neighbours, so a stack stays flush; the inside of every screen's *available* area (panels excluded). x is settled first,
  then y with x applied. The group snaps as a whole; its members do not attract each other.
- **Placement.** Module windows are remembered like the player's (`[window_equalizer]`, `[window_playlist]`; `Settings::placementKeys()`), relative to
  their screen, 400 ms after the last change and at exit, never while hidden / minimized / maximized; `resolvePlacement` brings a window back on screen.
  The player's own window is `WindowMemory`'s, under the mode `"detached"`. First time, a module appears **below the player in the stack's order, as wide
  as the player**: that is docked, so the detached layout starts exactly where the stacked one was. (`ui/WindowScreens.h` holds what `WindowMemory`
  and `WindowGroup` share.)
- **Sizes.** The equalizer is as high as its module (min = max height, no top / bottom grip: `ResizeHandles.allowed`) and may be made wider. The playlist can
  be made taller: the window's extra height is given to the module (`PlaylistModule.extraHeight`, added to the list's 8 rows) and is zero again in the stack.
  The resize itself is the window system's (`startSystemResize`): it does not snap.
- **Quitting.** A window that refuses a close keeps Qt from quitting (`Qt.quit()` closes every window first), so the module windows accept it; and the
  same close is sent to every window when the application quits, so the owner (`Main.qml`) treats it as "hide this module" only while `quitting` is
  false (set when the player closes or Quit is chosen). Found by running the real application: the first version saved both modules as hidden at every exit.
- **Order of a mode change** (`changeMode`): `changingMode` holds the module windows back and keeps the stack's height handler quiet; the old placement is
  written, the modules leave (or join) the stack (`detachedLayout`), the player's window is resized and placed, *then* the module windows appear, below
  it. (Letting the setting itself change the stack height shrank the window before its stacked placement was saved.)
- **Not done on purpose / known:** no snapping while *resizing* (only moves); no keyboard way to move a window (11.2); modules cannot be put back
  in the player's window by dragging (View ▸ Separate windows again); the vertical size of a playlist that is rolled up when the application quits is
  not kept (the window is its strip then); a hand-edited layout with a module window far off the screen is pulled back, not re-docked.

## ADR-0031 — Skin package, manifest and loader (7.1)
- **Date:** phase 7.1. **Status:** accepted. Implements ADR-0003 (data only, no code) and extends ADR-0008 (same `skin.json`, still `schemaVersion` 1: additive).
- **A skin is a folder or a `.pulseskin` file** (a ZIP). The skin id is the folder name / file name without the extension and follows the same rule as
  `Settings::isValidSkinId` (`[A-Za-z0-9][A-Za-z0-9._-]{0,63}`; duplicated in `skins::isValidSkinId` because `pulse_skins` does not depend on `pulse_settings`).
  `skin.json` sits at the root; in an archive it may also sit inside **one** top-level folder (what "zip this folder" makes), never deeper.
- **Manifest** (`parseSkinManifest`): required `schemaVersion`, `name` (1-60 chars) and `tokens` (may be `{}`); optional `author`, `version` (`1`, `1.2`, `1.2.3`, `-suffix`),
  `license`, `description` (one line each, length-capped, no control characters), `preview` (`.png`), `assets.fonts` (≤ 6 `.ttf`/`.otf`) and `assets.icons`
  (≤ 64, `{name: "path.svg"}`, `name` = `[a-z0-9-]{1,40}`, i.e. the built-in icon names, which the skin overrides in 7.2). The tokens are parsed by the existing `parseTheme`.
  Same policy as the tokens: **strict on what is present, lenient on unknown keys** (a newer skin with extra keys still loads). The manifest is capped at 256 KiB.
- **Everything a skin names is a safe relative path** (`isSafeSkinPath`): forward slashes, no `..`/`.`/empty segment, no leading `/`, no `\`, no `:`, no control character, ≤ 200 chars.
  Extensions are checked by the manifest, content by the loader. Files are only read if the manifest names them; other files in the package are ignored.
- **Content checks** (`SkinLoader.cpp`): preview = PNG signature + header says ≤ 1024×1024 px and ≤ 1 MiB; fonts = TrueType / OpenType signature (collections refused) and ≤ 3 MiB;
  icons = well-formed SVG ≤ 64 KiB with **no DTD/entities, no `<script>`, `<foreignObject>`, `<iframe>`, `<image>`, `<a>`, `<style>`, no `on…` attribute and no `href` other than `#id`**.
  Qt's SVG renderer already does not run scripts or fetch URLs; this is defence in depth and keeps skins reviewable.
- **ZIP reading is done in-house** (`ZipArchive`, ~270 lines over zlib's `inflate`) rather than with `QZipReader` (Qt private API: no stability guarantee and its headers need an extra package, not installed here) or
  a new third-party library. It never writes to disk (entries are inflated into memory), so zip-slip cannot happen by construction; names are validated anyway and **one unsafe name
  refuses the whole archive**. Also refused: encryption, ZIP64, multi-disk, methods other than stored/deflate, Unix symbolic links, duplicate names (case-insensitive), > 256 entries,
  > 8 MiB per entry, > 40 MiB inflated in total, > 48 MiB archive, local headers or data outside the file area. Declared sizes are checked **before** inflating and the output buffer
  is exactly that size (+ 1 byte to detect a longer stream), so a "zip bomb" cannot allocate more than announced; the CRC-32 is verified. New dependency: **zlib** (system on Linux,
  vcpkg on Windows).
- **A folder skin cannot read outside itself**: the resolved (canonical) path of every file must stay under the skin's canonical root, so a symbolic link to `/etc/passwd` is refused
  (a link that stays inside is fine). Qt resource folders (`:/…`, the built-in skins) have no links and skip that check.
- **`SkinCatalog(builtinDir, userDir)`**: `rescan()` lists sub-folders and `*.pulseskin` files (stray files and ids that are not valid are ignored with a log line; ≤ 200 skins) and reads
  **only the manifest**, so a long list stays cheap; an unusable skin is **listed with its error** (the selector can grey it out and say why) instead of vanishing. **A built-in id
  wins** over a user skin of the same id (a user cannot replace the fallback). `load(id)` reads everything and returns an immutable in-memory `Skin` (tokens, preview, font and icon bytes):
  applying it in 7.2 cannot fail half-way and does not touch the disk again.
- **Fallback** (`resolve(id)`, never fails): unknown / invalid / unreadable skin → built-in `pulse-glass-dark`, with `fallback = true` and the reason (for a message in the selector);
  if even that cannot be read → the compiled-in `ThemeTokens` defaults. Nothing throws, and a bad skin is never half-applied.
- **User folder:** `~/.local/share/pulse/skins` (Linux), `%APPDATA%\PULSE\skins` (Windows) (`SkinCatalog::defaultUserDir()`); not created automatically.
- **Not done on purpose:** the catalog is not wired to the application or to `Theme` (7.2); fonts and icons are validated but not registered (7.2); no `.wsz` import (post-1.0, ADR-0003);
  no signature / trust model (a skin is data and can only change the look; the worst a hostile one does is look ugly or be refused); no layout in the manifest (7.4, if needed).

## ADR-0032 — Skin selector and hot swap (7.2)
- **Date:** phase 7.2. **Status:** accepted. Builds on ADR-0031 (the catalog and the loader are unchanged except for two additive fields).
- **`SkinManager`** (`src/ui/`, QML singleton, app-owned like `LanguageManager`) holds the `SkinCatalog` (built-in skins = the embedded `:/qt/qml/Pulse/Ui/skins`, plus the user folder) and the `Theme`
  it drives. `start(id)` (launch) uses `resolve()`: an unknown or broken skin gives the built-in default **and the preference is left alone** (`failedSkin` / `failedReason` tell the selector), the same
  rule as the output device. Only a choice made in the selector (`apply()` → `skinChosen`) is written to `Settings.skin`.
- **A swap is all or nothing.** `apply(id)` reads the whole skin first (ADR-0031: nothing half-applied), then registers its fonts (`QFontDatabase::addApplicationFontFromData`; a font Qt refuses fails the
  switch **before** anything changes), replaces the icons, applies the tokens, and only then releases the previous skin's fonts. On failure the current look stays and `failedSkin` / `failedReason` are set.
- **`Theme` is app-owned** (`Theme::create` returns the instance made in `main`) and therefore **not default-constructible**: Qt prefers the default constructor to `create()` for QML singletons, so a default-constructible
  `Theme` would silently give QML its own copy that the selector does not drive (found while verifying; `static_assert` in `test_theme`). `Theme::applyTokens()` always notifies and bumps `skinRevision`
  (a skin may differ from the last one by its icons alone).
- **Icons:** the skin's SVGs replace the built-in ones of the same name (`setSkinIcons`, mutex-guarded: images are rendered on Qt's loader threads); an icon the skin does not name, or whose SVG Qt cannot
  draw, stays the built-in one. `currentColor` in a skin icon follows the colour the UI asks for. `Icon.qml` puts `Theme.skinRevision` in the image URL so every icon is requested again after a swap.
- **Previews:** the list shows, per skin, its `preview` PNG (`image://pulse-skin-preview/<id>?v=<scan>`, served on demand by `SkinPreviewProvider`, which reads only that one file, never the fonts and icons) or,
  when the skin has none, a sample drawn from its tokens (colours, corner radius). `SkinInfo` therefore also carries the manifest's `tokens` and `hasPreview`.
- **UI:** View ▸ "Skins…" opens `SkinsDialog` (a card per skin: preview, name, author, version, description, "In use"; an unusable skin is greyed out with its error; click / Enter / Space applies it).
  The list is rescanned each time the dialog opens, and there are "Open skins folder" (creates `~/.local/share/pulse/skins` / `%APPDATA%\PULSE\skins` first) and "Refresh" buttons.
- **Not done on purpose:** no live preview before applying (apply is instant and reversible), no skin install/import from inside the app (drop it in the folder), no watching of the folder
  (rescan on open / on the button), no per-skin cache of previews (the PNGs are small and read on demand).


## ADR-0033 — Shipped skins, `insetTint`, skin guide (7.3)
- **Date:** phase 7.3. **Status:** accepted. Builds on ADR-0031/0032; no change to the package format or the loader.
- **Four built-in skins**, one folder each under `/skins` (`pulse-glass-dark` = default and compiled-in fallback, `pulse-neon`, `pulse-light`, `pulse-retro`), all embedded as
  `:/qt/qml/Pulse/Ui/skins/<id>/…` by a CMake glob (skin.json, preview.png, icons, fonts): a new built-in skin is a new folder, nothing else. Same licence as the app (GPL-3.0-or-later), authored for this project.
  *Retro* is an original take on "classic desktop player": square corners, slim title bar, monospace (the bundled JetBrains Mono: no new font), green LCD accent, no animation, and six redrawn transport icons
  (`play`, `pause`, `square`, `skip-back`, `skip-forward`, `eject`: solid shapes, miter joins, `currentColor`). No asset, name or colour table taken from another player.
- **New colour token `insetTint`** (additive, schema still 1, default `#00000047` = the former hard-coded `rgba(0,0,0,0.28)`): the recessed areas (clock display, equaliser wells, playlist, shaded header) were a black veil
  written in QML, which made a light skin look like a grey slab. It is now a token (`Theme.insetTint`), so every skin picks its own (Light uses a 7 % veil). Skins that omit it keep the old look.
- **Previews** are 320 × 161 PNGs of the real player (captured from the app, composited on a neutral gradient since the glass has no desktop to blur offscreen; the spectrum bars were drawn with the skin's own gradient because
  no audio device exists offscreen). Every shipped skin has one; the selector falls back to a token-drawn sample for skins without.
- **Guard rails in tests** (`test_skinloader`): exactly the four expected skins load, have distinct names and tokens, a description, a preview of sensible size, and **legible colours**: `text` ≥ 7:1 and `textMuted` ≥ 4.5:1 on the opaque tint over a black or a white
  wallpaper, `accent` / `danger` ≥ 3:1 there, and on the glass tint over a mid-grey wallpaper ≥ 60 % of those text ratios (glass over an arbitrary blurred wallpaper cannot be guaranteed: it is why `solidTint` exists).
  Neon's and Light's glass tints were given a little more opacity (`B8`, `D0`) to keep margin over bright / dark wallpapers; the default skin's glass is the weakest over a white wallpaper (≈ 3:1), as designed.
- **`docs/SKINS.md`** is the user guide (10-minute path, every token with its effect and range, icons, fonts, packaging, limits, licences); **`docs/skin-template/my-skin/`** is the commented model
  (JSON has no comments: notes are keys named `"//"`, which the lenient parser ignores). A test loads the template as-is and checks that it describes the default look. It is not built into the app (it would show up in the selector).
- **Not done on purpose:** no per-skin layout (7.4, only if needed); no `.wsz` import; the template is not installed by the application (copied by hand from the repository / documentation).

## ADR-0034 — Player layout in the skin manifest (7.4)
- **Date:** phase 7.4. **Status:** accepted. Tier 2 of ADR-0003. Builds on ADR-0031 – 0033; the package format and the loader's guarantees are unchanged (schema still 1: the new block is optional).
- **Scope chosen with the user: the rows of the player module only.** An optional `layout.player` block (`SkinLayout.h`, `parsePlayerLayout`) with `zones` (ordered subset of `display`, `seek`, `levels`, `controls`; `display` and `controls` required, the other two are hidden when left out),
  `clock` (`left` / `right`), `displayHeight` (84 – 160), `volumeBalance` (`side` / `stacked`), `buttons` (`split` / `stacked`), `margin` (6 – 24). Defaults = the current look, so no layout = a pixel-identical player (checked offscreen: default → Retro → a test skin → default gives
  the same geometry and image). **Not in scope, on purpose:** free x/y placement of elements (would redraw `PlayerModule`, fight resizing, the mini-player, accessibility and translations), the module stack (the user's `moduleOrder` / visibility stay theirs), window size limits, the mini-player.
- **Same strictness as the tokens:** a known key with a wrong value (unknown zone name, a zone twice, no `display`, a number out of range or with a fraction, a wrong type) refuses the whole skin with the key in the message (`layout.player.clock: expected "left" or "right"`); unknown keys are ignored (forward compatible).
  The parser never returns half a layout. The player cannot be made unusable: the buttons and the display cannot be left out; `seek` / `levels` only hide controls that have a keyboard shortcut anyway.
- **Applied with the tokens, in the same atomic swap:** `Skin.layout` → `Theme.applyTokens(tokens, name, layout)` → six `Theme.player…` properties on the existing `tokensChanged` signal. A skin without layout puts the default arrangement back (nothing is inherited from the previous skin). Strings (not enums) cross to QML: the values are validated once, in C++.
- **QML:** `PlayerModule` keeps its four rows as they were and only places them: `zoneY(id)` stacks the shown rows in the skin's order (6 px next to the display, 2 px between others; top = margin, bottom = two thirds of it, which gives 12 / 8 by default), so `implicitHeight` follows.
  The display positions the clock, the divider and the text with **x / width, not anchors**: taking an anchor away (left → right → left) leaves the item at the stretched width Qt gave it (found while checking the swap back to the default skin).
- **The window follows the player:** `Main.qml` adds `player.layoutExtra` (player height − the default one) to the extra height already tracked for the stacked modules (`modulesExtra`), so a skin 85 px taller makes the window 85 px taller and the minimum follows; going back restores both. The module area keeps only the modules' height.
- **Known limits:** Tab still visits the controls in source order, not in the skin's order (re-parenting the rows would be needed); the display height range keeps the spectrum ≥ ~20 px; Retro's preview was recaptured (real player, bars drawn with the skin's gradient, as in ADR-0033); the three other skins keep the default arrangement on purpose.

## ADR-0035 — Library database: Qt Sql, schema v1, migrations (8.1)
- **Date:** phase 8.1. **Status:** accepted.
- **Qt Sql with the `QSQLITE` driver, not a separate SQLite binding.** No new dependency (Qt is already required; its SQLite is bundled in the plugin on Windows, the system one on Fedora), a per-thread connection model that suits the
  scanner thread (8.2), and the same API on both platforms. Cost: the `qsqlite` plugin must be deployed (`windeployqt`; RPM/Flatpak: part of `qt6-qtbase`; to note in 11.3) and FTS5 must be present in the bundled build (needed by 8.4:
  checked then, with a fallback to `LIKE` on a normalised column if it is not). Not used: `QSqlTableModel` (the library module gets its own models in 8.3).
- **Versioning by `PRAGMA user_version`**, one transaction per step (`BEGIN IMMEDIATE`, re-read of the version once the lock is held so that two connections racing to upgrade apply a step once, statements, version bump, `COMMIT`; DDL is transactional in SQLite).
  Steps are data (`Migration{version, description, statements}`), numbered 1, 2, 3… without gaps (checked); a shipped step is never edited. A database **newer** than the application is refused and left untouched: the library stays unavailable rather than being
  downgraded or "repaired". No automatic backup before an upgrade (a failed step rolls back; revisit if a step ever rewrites data).
- **Schema v1:** `folders` (watched roots; `path` unique), `tracks` (one row per file: `path` unique, `size_bytes` + `mtime_ms` for the incremental scan, tags, `added_at`, `play_count`, `last_played_at`, `missing`), `play_history`
  (one row per play). Times are Unix milliseconds (UTC). Unknown tags are `''` / `0`, never `NULL` (only `last_played_at`, "never", and `folders.last_scan_at` are nullable). `artist`, `album`, `album_artist`, `title`, `genre` are `COLLATE NOCASE`
  (ASCII folding only: the UI sorts non-ASCII text with `QCollator` in 8.3). Paths are stored absolute, cleaned and compared byte for byte (the scanner normalises; case-insensitive Windows paths are its concern).
  Deleting a folder deletes its tracks and their history (`ON DELETE CASCADE`); a file that merely disappeared is flagged `missing` (8.5) and keeps its history. Indexes: foreign key, `(artist, album)`, `(album_artist, album)`, `added_at DESC`, partial
  `play_count DESC WHERE play_count > 0`, partial `last_played_at DESC WHERE … IS NOT NULL`, and the two of `play_history` — a test checks with `EXPLAIN QUERY PLAN` that the "recent", "most played", "recently played", artist/album and cascade queries use them.
- **Denormalised on purpose:** no `artists` / `albums` tables. At 50 000 rows a `GROUP BY` over an index is instant, and a scan then has nothing to reconcile; revisit only if the 8.5 load test says otherwise. FTS5 (8.4) and duplicate detection (8.5) arrive as migrations 2 and 3.
- **Connection:** `foreign_keys=ON` on every connection (off by default in SQLite), WAL + `synchronous=NORMAL` for files (a refused WAL switch is not fatal and retried at the next opening: it can lose the race when two connections create the file), 5 s busy timeout.
  One `LibraryDatabase` per thread. A file that is not a database (header check only: code 26 / 11 on the first read) is renamed `<path>.bad` with its journal files removed and replaced by a new one (`recoveredFrom()` tells the caller to rescan), like `pulse.ini`;
  a path that is a directory or cannot be written is a plain `CannotOpen`, never renamed. A full `integrity_check` is not run at opening (seconds on a big library).
- **Not wired into the application yet** (`main.cpp` unchanged): the first consumer is the scanner (8.2). File: `~/.local/share/pulse/library.db`, `%LOCALAPPDATA%\PULSE\library.db` (local, not roaming: large, rebuildable, full of this machine's paths).

## ADR-0036 — Library scanner: incremental, one worker thread, missing ≠ deleted (8.2)
- **Date:** phase 8.2. **Status:** accepted.
- **Three layers in `pulse_library`:** `scanFolder()` (synchronous, takes the `QSqlDatabase`, a cancel predicate and a progress callback: unit-tested with no thread), `LibraryFolders` (add / remove / list watched folders), `LibraryScanner` (the `QObject` the UI uses:
  one `QThread` at low priority so that playback is never starved, a private `Worker`, queued requests, results as signals). One worker thread, requests in order: SQLite has one writer anyway, and scanning two disks in parallel would not be faster on a spinning one.
- **Incremental = size + modification time.** A file whose size and mtime equal its row is not read (the tags are the expensive part). A changed file is re-read and **updated in place** (`INSERT … ON CONFLICT(path) DO UPDATE`): the row id, `added_at`, `play_count`, `last_played_at`
  and the history survive a re-tag. Not used: content hashes (reading every file defeats the purpose), inode numbers (not portable). Known blind spot: a file edited without changing size or mtime is not noticed (a full rescan would be a "force" option, not needed yet).
- **A vanished file is flagged `missing`, never deleted** (the schema's intent, ADR-0035: the history of an unplugged disk survives), and un-flagged if it comes back unchanged. It is done in 8.2 rather than 8.5 because an incremental scan that never notices removals leaves dead rows;
  8.5 adds what the user sees (missing view, purge, relocate). **Nothing is flagged when the scan is cancelled, when the root folder is unreadable, or on any error:** only a scan that walked everything may conclude that the rest is gone. (An unmounted disk whose mount point is an empty directory
  does flag everything — which is exactly what `missing` is for — and the next scan restores it.)
- **Cancellation by epoch.** `cancel()` increments an atomic counter; each request carries the value it was made under and is void once it differs — running (polled between files) or still queued. Requests made after the call are unaffected, so "cancel, then ask again" works without races.
  `removeFolder` ignores it (a user decision, not part of a scan). The destructor cancels, waits for the worker and closes its connection in that thread (a `QSqlDatabase` connection must be closed by the thread that opened it).
- **Walk:** own loop over `QDir::entryInfoList` (hidden entries skipped, as in `expandPaths`; audio = `hasAudioExtension`); links to folders are followed and each *real* folder (canonical path) is entered once, which also ends link loops; depth capped at 64. No file-count limit (the drop-a-whole-disk guard of 5.2 is
  about queueing, a library is meant to be big). Unreadable files (recognised extension, tags unreadable) are skipped and counted, never stored — a row with no tags and no duration would be noise; they are retried at each scan (cheap).
- **Writes:** rows go in transactions of 200 (short write locks for the UI's reads in WAL, few fsyncs); unknown tags are bound as `''` / `0` through a helper that never yields a null `QString` (the 8.1 instruction); paths are stored as the walk produced them (absolute, cleaned, links not resolved).
- **Overlapping folders.** `tracks.path` is unique, so two watched folders must not overlap. A folder inside a watched one is refused (`Covered`, the caller can say "already included in …"); a folder that contains watched ones **absorbs** them in one `BEGIN IMMEDIATE` transaction: their tracks are re-parented
  (ids and history kept) and the empty old rows deleted. Comparison is by whole path components (`/music2` is not inside `/music`), case-insensitive on Windows only.
- **Progress:** a snapshot of the counters about every 100 ms and a last one at the end, as a signal (queued to the UI thread). `libraryChanged()` is emitted only when rows were written, so views do not reload after a scan that found nothing new.
- **Not wired into the application yet** (`main.cpp` unchanged): 8.3 owns the `LibraryScanner` (and the choice of folders). Dependencies added to `pulse_library`: `pulse::metadata` and `pulse::playlist` (private; for `readMetadata` and the audio-extension list); AUTOMOC is now on for it.
- **Checks:** `test_libraryscan` (20 cases: tags of every kind of file, tagless files, "not read again" proven with a same-size same-mtime file, update keeping history, missing / restored, cancellation, unreadable root, link loops, overlap rules, thread signals, cancel vs. removal, destruction mid-scan);
  clean under ASan + UBSan; ThreadSanitizer reports only hand-off points through the uninstrumented system Qt (see PROGRESS), so there is no clean TSan run.

## ADR-0037 — Library module: what it shows, how it reads, how it plays (8.3)
- **Date:** phase 8.3. **Status:** accepted.
- **A fourth stacked module, hidden by default.** `Settings.libraryVisible` / `libraryShaded`, third in `moduleOrder` (a file written before 8.3 gets it appended by the existing sanitiser), a `DetachedWindow` of its own in the detached layout, **Alt+L** (Winamp's
  shortcut for its media library), an "ML" toggle in the player, View ▸ Library / Roll up the library. Hidden by default because the library is empty until the user adds a folder, and the window would otherwise be 390 px taller for nothing. The full stack
  (player + EQ + playlist + library) is taller than a 1080p screen: the user hides or rolls up modules, as with Winamp (not solved by a smaller library: the table needs its rows).
- **Layout: sources · Artist · Album on top, the track table below** (not a left tree with two panes beside the table: at the module's 520 px the table would be 250 px wide). "Sources" is the tree of the spec reduced to what exists in 8.3: *All music* and one entry
  per watched folder (with counts); *Recently added / Most played / History* join it in 8.4 as more entries of the same list, which is why it is a list of entries with a `kind` and not a hard-coded set of rows.
- **Artist = album artist if the tags give one, else artist.** Grouping by performer would split every compilation into one entry per track; grouping by album artist is what Winamp's and every other player's Artist pane do in practice. An album belongs to that artist, so two
  artists' "Greatest Hits" are two albums, and picking one while "All artists" is chosen filters the tracks by that album *and its artist* (`trackFilter()`).
- **The UI thread reads, synchronously.** The controller has a read connection of its own (the scanner owns the write one, WAL) and runs the four queries on the UI thread when something changed or a choice was made: 20 000 tracks take ~50 ms for the table and ~15 ms for
  the lists (`test_libraryquery`), well below what a click can show. Revisit with the 50 000-track test of 8.5 (and when 8.4's search types a query per keystroke: it may need an async path then). Not used: `QSqlQueryModel` / `QSqlTableModel` (no control over the sort,
  the grouping or the selection), a model that fetches lazily (SQLite's `OFFSET` is not free and the table needs the total length and the selection by row).
- **Sorting is `QCollator`'s, not SQLite's.** SQLite folds ASCII only, so "Émile" would sort after "Zoé". Artists and albums are sorted with the user's collator (case-insensitive, numeric: "Track 2" < "Track 10"); tracks are sorted by the *ranks* of their artist and album
  (computed once on the distinct names), then disc, track number, title: integer comparisons, so a big library does not pay for 800 000 collator calls. "No artist" and "no album" are last. Grouping stays in SQL (`NOCASE`), so "AC/DC" and "ac/dc" are one artist.
- **Playing replaces, adding appends; nothing selected means "all that is listed".** Play / double-click / Enter = `PlayerController.openMedia` on the selected tracks' paths (the playlist is replaced and the first starts), as Winamp's ML does and as File ▸ Open does; "Add to playlist" = `addMedia`.
  With no selection both act on the whole table, so "pick an album, press Play" works. (Not done: playing the whole table *starting at* the clicked track — a double-click on one track plays that track alone; revisit if it feels wrong.)
- **The scanner starts with the application, visible module or not** (`LibraryController::start()`: list what is stored, then an incremental scan of every watched folder, cheap when nothing changed), so the library is current when the user opens it. Reloads asked for by
  the scanner are coalesced to one per 500 ms (a long scan reports every batch of 200 rows); the last one, at `finished`, is immediate. A removed folder reloads at once.
- **Removing a folder asks first** (a dialog in the module): it deletes the tracks' play counts and history (ADR-0035's cascade), which the user cannot get back. Adding a folder that is already watched or inside a watched one is *not* an error: a one-line notice in the
  module's status area says so ("already included in Music"); the scanner's own overlap rules (ADR-0036) decide.
- **Unavailable library** (driver missing, unusable file, written by a newer PULSE): `Library.available` is false, the module says why in the table area and disables its buttons, every controller method is a no-op. The rest of PULSE is unaffected.
- **Checks:** `test_libraryquery` (11 cases: counts, album-artist grouping, case merging, collation, same-named albums, filters, "no artist" is a choice and not "any", missing tracks hidden, file-name titles, 20 000 tracks timed), `test_librarycontroller` (10 cases: the selection
  rules, selection kept across reloads, `QAbstractItemModelTester`, unusable database, real scan of a temporary folder, the narrowing chain, fall-back when a choice disappears, notices, play / add into a real player on the null backend, restart rescans), `tst_librarymodule.qml`
  (22 cases against a stand-in `Library`), `test_settings` (+1, order of three), a run of the real application offscreen (scan of a folder with five tagged files, lists, selection, playing, detached window), and ASan + UBSan on the three library test programs (clean, no leak).

## ADR-0038 — Library search, smart views, play counting (8.4)
- **Date:** phase 8.4. **Status:** accepted.
- **Search = an FTS5 index kept by triggers (migration 2).** `tracks_fts` is a *contentless* FTS5 table (the index only; the text stays in `tracks`) over title, artist, album, album artist, genre and `name`, with `unicode61 remove_diacritics 2` (case and accents folded: "emile" finds "Émile", whichever way either is written, composed or decomposed)
  and `prefix='2 3'` (so "qu" → "Queen" does not scan every word). Three triggers on `tracks` (insert, delete — also when `ON DELETE CASCADE` removes a folder's tracks —, update of the tags or the path) keep it in step: **the scanner knows nothing of the index**, and an upsert that re-tags a file updates it. The first fill indexes the rows a 8.3 database already holds.
  A *contentless* table needs the old values to forget a row, so the three triggers and the first fill take their values from one SQL fragment (`ftsValues`): they cannot drift apart. `UPDATE OF` the indexed columns only, so a play counter bump does not touch the index. Not used: `LIKE '%…%'` (cannot ignore accents, scans every row), an external-content table (needs every indexed column to exist in `tracks`; `name` does not),
  a second copy of the text in the FTS table (doubles the size for nothing). Cost: FTS5 must be in the SQLite that Qt loads. Fedora's has it; **Windows' `qsqlite` is not verified** (ADR-0035 noted it). If it lacks it, migration 2 fails, nothing changes in the file (atomic step) and the library says so — acceptable for a first release candidate, to settle in 11.3 with the packaging.
- **What the user types is never FTS syntax.** `searchExpression()` makes every run of letters / digits / combining marks a quoted prefix term (`"que"*`), joined by an implicit AND; everything else separates ("AC/DC" is `"ac"* "dc"*`). `title:x`, `a OR b`, `NEAR(`, a lone quote or `*` are just words or nothing, so no input can make the query fail (tested). A text with no word is no search.
- **The search narrows everything, inside the current source.** It is one more condition of the filter, applied to the artist list, the album list and the table, within the chosen folder or view. (Not done: searching the whole library whatever is chosen — "look in what I am looking at" is what Winamp's and every list-with-a-filter box do, and "All music" is one click away.) The cost: a chosen artist who has no matching track disappears from the Artist list while typing, and the choice falls back to "all artists"
  (the existing fall-back of 8.3); it is not restored when the box is emptied. The track table keeps the record-collection order, not a relevance order: with a prefix search there is no meaningful score, and a stable order keeps rows from jumping while the user types.
- **Typed text is applied 150 ms after the last key, synchronously, on the UI thread** (ADR-0037's "revisit when 8.4 types per keystroke"): measured on 20 000 tracks, a search with its three lists takes 16–24 ms, the worst case (a single letter matching everything) 53–84 ms. No async path, then; the 50 000-track test of 8.5 decides again. Emptying the box applies at once.
- **Smart views are entries of the sources list, not a fifth pane.** *Recently added*, *Most played*, *Never played*, *History* follow the folders (entries of `kind "view"`; their names are worded by the QML, like "All music", so they follow the language). Choosing one sets a `LibraryView` in the filter and clears the folder: the three lists and the table then show that view, so "Most played, by Queen" is two clicks. Ranking views are a **top-200** (`kViewLimit`: a subquery with `ORDER BY … LIMIT`),
  and the search, artist and album apply *inside* the 200. *Never played* is the complement (`play_count = 0`) and is not capped. A ranking view orders the table by its own key (added date, plays then last play, last play), ties broken by the collection order — so a library just scanned does not look random. Not used: a separate view selector (more height for something that is a list of entries anyway).
- **An extra column says why a track is in the view** (`stat`: when it was added, how many plays, when it was last played), appearing only for those three views; the module sizes it (a number is narrower than a date). The value is read by the same query, so it costs no second pass.
- **"History" lists each track once, at its last play.** The per-play rows of `play_history` are written (ADR-0035 designed them, and a later statistics view needs them) but not shown: a history of 3 000 plays of the same 40 tracks would drown the view, and the panes would then count plays, not tracks. If a per-play history is wanted, it is a view over `play_history` and needs no schema change.
- **A play is counted by listening, not by loading.** `PlayTracker` (pure logic, in `pulse_library`) counts the time the player spends *playing* the loaded track; at half the track's length (at most 4 minutes — the rule scrobblers use; 30 s when the length is unknown) the play is recorded, **once per loading** (so repeat-one counts every round, skipping a track after 10 s counts nothing, a pause stops the clock, a seek does not move it).
  `LibraryController` feeds it from `mediaChanged` / `stateChanged` and a 250 ms timer that runs while playing (elapsed time from a monotonic clock, not the position). It counts any track of the library whatever started it (library, playlist, command line); a file outside the library is ignored. Not used: counting at load (every skipped track would count), counting at the end (a track you listen to 90 % of then stop would not).
- **Recording a play is a short write on the UI thread** (`recordPlay`: `BEGIN IMMEDIATE`, bump `play_count` + `last_played_at`, insert a `play_history` row, commit — one transaction, so the counter and the history cannot disagree). It runs next to the scanner under WAL with the 5 s busy timeout; the scanner's transactions are 200 rows, so the wait is far below that. Not routed through the scanner's thread: its queue is busy for the whole of a scan, and a play would be recorded
  long after it happened. The views that depend on plays reload (coalesced, 500 ms) after a play; the others only refresh the counts next to the views.
- **Checks:** `test_librarysearch` (29 cases: the expression, hostile input, accents and case, prefixes, fields, the index through edit / delete / upsert / cascade, an 8.3 database upgraded, untitled files, the views and their ties / caps / combination with folder, search and artist, counts, `recordPlay`, `PlayTracker`'s rule, speed on 20 000 tracks), `test_librarycontroller` (+5: delay, views as sources, plays moving a track between views, a real 1 s file played on the null backend counted once, an early stop and a pause not counted),
  `tst_librarymodule.qml` (+11), ASan + UBSan on the five library test programs, and the real application offscreen (search, the four views, one real play). `test_librarydatabase` and `test_librarycontroller` were updated for the second migration and the four extra source rows.

## ADR-0039 — Following the folders, missing and moved files, duplicates, the 50 000-track test (8.5)
- **Date:** phase 8.5. **Status:** accepted.
- **Following = `QFileSystemWatcher` on the directories a scan walked, then a scan of that folder.** `FolderWatcher` (UI thread) watches `ScanSummary::directories` (the scan already walks every directory, so no second walk; a stopped scan reports none and leaves the watch as it was). A folder that has been **quiet for 2 s** is reported (a copy raises many events and the file must be whole to be read), or at the latest 30 s after the first event under a steady stream; the controller answers with `rescanFolder(id)`,
  whose end re-arms the watch with the new directory list, so a new sub-folder is followed from the scan that found it. The watcher hears files created, deleted and moved **in** a directory, not a file rewritten in place (its mtime/size is picked up by the next scan: start-up, "Rescan", or any change in that directory). Not used: watching every file (thousands of descriptors for nothing), a periodic full rescan (cost on a big or networked disk), a recursive native API per platform (`QFileSystemWatcher` already does inotify / ReadDirectoryChangesW).
  The system's limit (`fs.inotify.max_user_watches`) is respected: a directory it refuses sets `Library.watchLimited` and that part is only seen by a rescan. 50 500 files in 8 002 directories are watched here (limit 276 128). **On/off in Options ▸ "Watch library folders"** (`Settings.libraryWatch`, default on, key `library/watch`); turning it on rescans everything (what happened while it was off is unknown). Hidden directories are not walked, so not watched.
- **Missing stays "flagged, never deleted" (ADR-0036) and becomes visible:** a *Missing files* entry of the sources list, present **only while something is missing** (an exception, not a place to go), listing the tracks with a **Location** column (the path; elided on the left so the file name stays). Play / Add are disabled there (the files are not there); **Forget** (with confirmation) deletes the selected rows, or all of them, with their play counts — only rows flagged missing can be deleted that way (`forgetMissingTracks` guards on `missing = 1`).
  Not done: relocating a folder by hand (a moved folder is found by the scan and joined by the rule below), forgetting automatically after some time (an unplugged disk must keep its history indefinitely).
- **A moved or renamed file keeps its history** (`adoptMovedFiles`, run at the end of a scan that added or lost files): a missing row and a live row with the **same size, the same length and the same title / artist / album** are the same file, and the live row takes the missing one's plays, last play, `added_at` and `play_history`, the missing row being deleted — **only when the pairing is unambiguous (exactly one of each) and the live row has never been played**, so nothing already counted is ever overwritten. It works across watched folders and whatever the order the folders are scanned in (the pass runs after each scan, over the whole database).
  Consequence, accepted: **a deleted copy folds into the copy that remains** (indistinguishable from a move; its plays go to the survivor and no "missing" row lingers); an external disk of copies of unplayed tracks that is unplugged is folded into the originals the same way, and its files come back as new rows when it returns. Two identical missing rows, or two identical live candidates, are left alone (missing stays missing).
- **Duplicates = same title and artist (case-insensitive) and lengths within 2 s** (`kDuplicateToleranceMs`), tracks without a title never (nothing says what they are), missing tracks not counted. A *Duplicates* entry of the sources list (always there: "none" is an answer), the copies listed **side by side** (title, artist, length, path) with the same Location column, and the usual artist / album / search narrowing. Migration 3 is the `(title, artist)` index the twin lookup uses; no stored key (it would go stale each re-tag).
  Limits: the case folding is SQLite's NOCASE (ASCII: "Émile" ≠ "émile"); the tolerance chains (A≈B, B≈C lists C with A); the same title and artist with other tags (live / remix of nearly the same length) are listed too; **no action is offered on duplicates** — deleting files from the disk is not the library's job, and removing only the row would be undone by the next scan. The view says which files, the user decides.
- **UI thread: still synchronous after the 50 000-track test** (see PROGRESS for the figures): the dearest read, the whole sorted table, is ~150 ms, one click on a source reloads the three lists and the table in ~200 ms, a single-letter search that matches everything the same; a normal search 1–35 ms. Judged acceptable for a click (a letter that matches the whole library is the worst case and the next letter narrows it), so **no async path**; revisit if it is felt on a real, colder machine. The duplicate count (a self-join, 25 ms) is skipped when a play only refreshes the counts (`queryViewCounts(db, false)`).
- **The load test is a test** (`test_libraryload`, label `load`, ~8 s: `ctest -LE load` leaves it out; `PULSE_LOAD_TRACKS=<n>` changes the size and scales the budgets): it writes 50 500 real tagged WAVs (RIFF INFO), scans them, lists, searches, plays, adds / removes / moves files under the watcher, and prints each time. The budgets are loose (several times what is measured) so that it catches a regression, not a slow runner.
- **Checks:** `test_librarywatch` (18: the watcher's quiet time, maximum wait, per folder, on / off, replacing directories; what a scan reports; adoption incl. ambiguity / already played / across folders / a deleted copy; forgetting; the missing and duplicates views and their counts; the index), `test_librarycontroller` (+4 with real inotify: a file arriving, watch off / on, a file leaving → Missing → Forget, duplicates), `tst_librarymodule.qml` (+6), `test_settings` (+1), `test_libraryload`; ASan + UBSan on the eight library / settings test programs; the real application offscreen with a scratch library.

## ADR-0040 — Covers: where they come from, the thumbnail cache, how QML gets them (9.1)
- **Date:** phase 9.1. **Status:** accepted.
- **Source order: the picture in the tags, then an image next to the file.** The embedded picture is read with TagLib's generic `complexProperties("PICTURE")` (ID3v2 APIC, FLAC / Vorbis pictures, MP4 `covr`, ASF, APE — one code path for every format, TagLib ≥ 2.0): the one typed "Front Cover", else the first. The folder fallback looks for `cover`, `folder`, `front`, `album`, `albumart` (that order, any case) as `jpg`, `jpeg`, `png`, `webp`, `bmp`. A picture that cannot be decoded counts as none *and the next source is tried* (a damaged embedded picture falls back to `cover.jpg`).
- **Nothing is extracted at scan time; a row that is drawn asks.** The 8.2 scanner is untouched. Reading the tags of 50 000 files for pictures nobody looks at would double the first scan; a visible row costs one tag read, once (the answer is cached, including "no cover"). Consequence: a first scroll through a never-seen library reads tags as it goes (off the UI thread, two threads); the covers of a folder with `cover.jpg` cost one decode per folder, not per track.
- **Thumbnails are files, named after their content.** ≤ 320 px on the long side, never enlarged, JPEG (quality 88) or PNG when there is transparency, `<sha-256 of the source bytes, 40 hex>.jpg|png` in `~/.cache/pulse/covers` (`%LOCALAPPDATA%\cache\PULSE\covers`). Naming by content makes an album's tracks share one file (4 tracks, 1 thumbnail — tested) and makes writing idempotent (two threads racing write the same bytes, through `QSaveFile`). One size serves everything: the list rows ask for 36 px, the module for ≤ 320 px; the provider scales down to the requested size, never up. 320 px is sharp at the module's default 150 px on a 2× display.
- **A small index remembers what was found** (`index.bin`, `QDataStream`, versioned): per audio file `size + mtime → thumbnail | "no picture of its own"`, per folder `directory mtime + the image's path / size / mtime → thumbnail | none`. A file whose size or date changed is looked at again; a folder whose date changed re-lists its pictures, and reuses the old thumbnail if the best picture is the same file (adding a track to an album does not re-decode the cover). Not a SQLite table: playlist files outside the library need covers too, and the cache must be deletable without touching the library. In memory (a hash per file looked at), written at most every 10 s from whichever thread asked and at exit; losing it costs re-reading tags, not thumbnails (named by content).
- **The index is untrusted input.** On load: magic, version, entry counts (≤ 5 million), the stream status, and **every thumbnail name must match `^[0-9a-f]{40}\.(jpg|png)$`** — a doctored index cannot make PULSE open `../../x`. Anything wrong ⇒ an empty index (tested with 7 hostile files).
- **Pictures from outside are bounded** (embedded pictures and image files ≤ 24 MB; ≤ 40 megapixels, refused from the header before decoding; aspect ≤ 10:1 — a banner or a strip is not a cover; ≥ 8 px a side). Test: a valid 41-megapixel PNG of a few KB is refused by the limit alone.
- **The cache is bounded** (`trim`: oldest files first down to 256 MB, once at start, on a one-thread pool that the application waits for at exit). Thumbnails whose file was trimmed are rebuilt when asked for (checked on every hit).
- **To QML: an asynchronous image provider, with an id made of safe characters.** `image://pulse-cover/<base64url(UTF-8 path)>`: a path may hold `?`, `#`, `%` (Qt URLs mangle them); decoding is strict (Qt's default decoder silently skips bad characters — a test caught it). `QQuickAsyncImageProvider` on a **pool of two threads of its own**, so a slow disk never holds up the icons (the engine's single image-loading thread serves every provider otherwise); cancelled requests are dropped before the work starts.
- **"No cover" is a 1 × 1 transparent answer, not an error.** QML logs a warning for every `Image` that fails; a list of tracks without covers would print one per row (seen in the first real run: `QQuickImage: no cover`). `CoverImage.hasCover` = `Ready && implicitWidth > 1`; the store refuses pictures under 8 px, so a real cover is never mistaken for it. The Qt image cache keeps the 1 × 1 as well, which saves the re-asking as a list scrolls back.
- **UI.** Module **Album Art** (`albumart`, hidden by default like the library, Alt+A, View ▸ Album art, an image button in the player's row, its own window in the detached layout — stretchable there, the picture grows). **It sits beside the stack, not in it** (changed after a first try that put it under the library: the full stack came to ~1 420 px): in the stacked layout it is a 220 px panel at the right of the window from the menu bar down — square cover on top, title / artist / album under it — and the window is **220 px wider** while it is shown, not taller. The height only grows when the panel (349 px with the menu bar) does not fit in the stack's own: `albumArtExtra` is the shortfall, so every height rule of `Main.qml` (minimum, resize, remembered size) works unchanged (player only 274 → 349 px; with the playlist 544, as without the panel). Width: `sideWidth` (0 in the mini-player and detached layouts, which `changeMode` flags before the window moves) adds to `minimumWidth` and resizes the window on show / hide, minimum first when shrinking, last when growing, as for the height. A saved size includes the panel. Its strip no longer drags it in the stack (it is not in the dock). The text is placed by coordinates, not anchors: an anchor set back to `undefined` is not released (found by a test: a Column kept `verticalCenter` and its height went negative). The cover itself: the cover whole (`PreserveAspectFit`: a landscape `folder.jpg` is not cut); an empty frame saying "No cover found" otherwise, `cache: false` so that a cover that changed on disk is seen. **Playlist rows and library track rows** get an 18 px thumbnail (`PreserveAspectCrop`), after the track number / before the title; the table's *Title* header moved right by the same 24 px; the *Missing files* view shows none (the files are gone). Existing `pulse.ini` files get the module appended to `layout/moduleOrder` (`sanitizedModuleOrder`).
- **Not done (and why):** no thumbnail in the library's *Album* pane (needs an album → file choice; the table shows them per track); no option to switch the thumbnails off (they cost a lazy read per drawn row; to add if a slow disk makes it felt); no cover for a track whose file is not there; no online lookup (9.3, opt-in); a cover rewritten in place without touching the folder or the audio file is not noticed until one of them changes.
- **Checks:** `test_cover` (50: the picture of flac / mp3 / ogg / m4a / opus, Front Cover preferred, first picture otherwise, no picture / unreadable files, scaling down and never up, embedded beats folder, 10 folder-name / order cases, a cover added / replaced / removed later is seen, one thumbnail per album, 8 refused inputs — text, truncated PNG, header claiming 100 000², a valid 41-megapixel picture, strips, a speck, random bytes, an over-size file —, a damaged embedded picture falling back to the folder, the index surviving a restart (files damaged without changing size or date: only the index can answer), 7 doctored indexes, a deleted thumbnail rebuilt, `trim` order, 4 threads × 30 files), `test_coverprovider` (14: ids round trip with `?#%`, accents, CJK, a 3000-character path; strict decoding; the answer; scaling; the empty image; 20 simultaneous requests; 30 cancelled requests), `test_settings` (+1, module order of 4), `tst_albumartmodule.qml` (12, three for the side panel), `tst_playlistmodule.qml` / `tst_librarymodule.qml` (+1 each); ASan + UBSan on `test_cover`, `test_coverprovider`, `test_settings`, `test_metadata` (3 runs, no leak); and the real application offscreen with a throw-away library (a track with an embedded picture, two with the same picture, one with `cover.jpg` 800 × 500, one without): rows, module, shading, two thumbnail files on disk, no QML warning.

## ADR-0041 — Local lyrics: sources and their order, the LRC reader, the module (9.2)
- **Date:** phase 9.2. **Status:** accepted.
- **Four sources, six steps; synchronised beats plain, what sits next to the file beats its tags.** (1) `<name>.lrc` next to the audio file with time stamps; (2) the time-stamped ID3v2 **SYLT** frame; (3) the tags' text field when it is itself LRC text (some taggers store an LRC in USLT / `LYRICS`); (4) that `.lrc` file as plain text when it has no time stamps; (5) `<name>.txt`; (6) the tags' text (USLT, Vorbis / APE `LYRICS` / `UNSYNCEDLYRICS`, MP4 `©lyr`, ASF `WM/Lyrics`). A file put next to the track is a deliberate act (it overrides a bad tag); a time-stamped text is always better than a plain one, whatever its place. The `.lrc` / `.txt` extension is tried in lower and upper case (exact name, not a directory scan: a folder of 5 000 files would cost a listing per track). The tags are read once, and only when no synchronised `.lrc` was found.
- **Tags: one generic path for the text, one ID3v2 path for SYLT.** The text goes through TagLib's property map (`LYRICS`, `UNSYNCEDLYRICS`) — the same code serves every format (checked on flac, ogg, opus, m4a, wma, mp3). SYLT needs the ID3v2 frame: looked for in MP3, FLAC, WAV and AIFF files (the formats that carry ID3v2 tags). A SYLT whose time stamps count MPEG frames (not milliseconds) or that is not typed "lyrics" (chords, events…) is ignored: frames cannot be turned into seconds without decoding the stream. Several SYLT frames: the first usable one. Lives in `pulse_metadata` (`EmbeddedLyrics`, Qt-free), the parsing and the choice in the new `pulse_lyrics` (Qt Core only).
- **The LRC reader is tolerant of what is written in the wild, and bounded.** Time stamps `[mm:ss]`, `[mm:ss.x]`, `[mm:ss.xx]`, `[mm:ss.xxx]` (the fraction separator may also be `:` or `,`; minutes up to 3 digits); several stamps on a line repeat the line; `[offset:±ms]` shifts every time (positive = the lyrics come earlier; never before 0); `ar` / `ti` / `al` / `by` / `length`… are information, not lyrics; the "enhanced" word stamps `<mm:ss.xx>` are dropped (the line keeps its own: no per-word karaoke); a line without a stamp is ignored in synchronised lyrics (section labels such as `[Chorus]`); an empty text with a stamp is a **gap** (kept: it ends the previous line's highlight). A text with no stamp at all is *not* LRC (returns nothing) and is shown as plain text. Stable sort by time. Bounds: 1 MiB per file, 5 000 lines, 2 000 characters per line (tested with ten thousand stamps on one line).
- **Text encoding is guessed, never assumed.** A byte-order mark decides (UTF-8, UTF-16 LE / BE, UTF-32 LE / BE); otherwise strict UTF-8; otherwise **Windows-1252** (what an old `.lrc` / `.txt` is, with its curly quotes in 0x80–0x9F, written out in a table: Qt has no built-in cp1252). A NUL byte in an 8-bit file means it is not text: ignored. Only regular files are opened (`QFileInfo::isFile`): a named pipe called `song.txt` would otherwise block the reading thread for ever (tested with a FIFO and a directory).
- **The controller reads nothing until a view looks.** `Lyrics` (`LyricsController`, singleton) follows `PlayerController::mediaChanged`; the files are read on **one thread of its own**, only while `Lyrics.enabled` — set by the module while it is shown *and* not rolled up (a `Binding` in `LyricsModule.qml`). Hidden module = no tag read per track. A newer request makes an older answer stale (generation counter, plus a check of the path); the destructor waits for the pool before anything goes. The same file loaded again (its tags were read) keeps its lyrics: no flicker. Enabling the module again re-reads when nothing was found (so a freshly dropped `.lrc` is picked up by hiding and showing the module, or `reload()`).
- **Following the song.** `activeLine` = the last line whose time has come (binary search on the sorted lines, recomputed at every position tick, signalled only when it changes), rounded to the millisecond (a seek to a line's own time lands on the line). `seekToLine(row)` plays from a line (synchronised lyrics only; a gap is not a target). The list keeps the active line in the middle (`ListView.ApplyRange`: it follows, but the pointer can still scroll in between — the view re-centres at the next change); other lyrics start from the top (`positionViewAtIndex(0, Beginning)` after the rows are in: `positionViewAtBeginning` left an offset origin after a long scroll, found by a test).
- **UI.** Module **Lyrics** (`lyrics`, hidden by default, Alt+Y, View ▸ Lyrics + Roll up the lyrics, an `align-center` button in the player's row, its own stretchable window in the detached layout; in the stacked layout it sits in the side column — see ADR-0042, which replaced a first version that stacked it under the library). Detached: a 170 px list (about 7 lines). Centred text; synchronised: the active line in the accent colour and slightly bigger, the others muted; plain: normal colour, scrolls. Footer: "Synchronized · .lrc file" / "Plain text · tags"… Nothing yet while it looks; "No track loaded"; "No lyrics found" + a hint on where they are looked for. Existing `pulse.ini` files get `lyrics` appended to `layout/moduleOrder`.
- **Not done (and why):** no per-word karaoke (enhanced LRC is read, the word times dropped); no `[mm:ss.xx]` in SYLT frames counted in MPEG frames; no editing, no saving to tags; no lyrics for the library's tables / search (not asked); no scan of lyrics at library-scan time (read on demand, like covers); no online lookup (9.3, opt-in); the `.lrc` / `.txt` are found by exact name only (`Song.LRC` yes, `song (lyrics).lrc` no); a lyrics file rewritten while its track plays is seen at the next track change, `reload()` or a hide / show.
- **Checks:** `test_lyrics` (52: 9 time-stamp formats, repeated stamps, sort, offset, info tags, enhanced words, untimed lines, gaps, non-LRC, 9 malformed stamps, bounds, `lineAt`; plain tidying; UTF-8 / 16 / 32 with BOM, cp1252, binary; USLT / SYLT of an MP3, SYLT in frames or typed "chords" ignored, the lyrics of flac / ogg / opus / m4a / wma written then read back, files with none, 150 damaged copies of a tagged MP3; the six-step order, upper-case extension, `.lrc` without stamps, empty / huge / binary files, a directory and a FIFO named like a lyrics file, a name full of `[ ] * ?`), `test_lyricscontroller` (15, real player on the null backend: nothing read while no view looks, follows the track, the active line with real seeks, `seekToLine`, stale answers dropped ×20, `reload`, same file again, hidden module, destroyed while reading ×20), `tst_lyricsmodule.qml` (16), `test_settings` (+1, module order of 5); ASan + UBSan on `test_lyrics`, `test_lyricscontroller`, `test_settings`, `test_metadata` (3 runs, no leak); the real application offscreen (a 40 s FLAC with a 30-line `.lrc`, one track without lyrics, one with a `.txt`): synchronised, plain and empty states, a jump by `seekToLine`, the view back on top for a new track, off in the mini-player (stack heights: see ADR-0042).

## ADR-0042 — The side column: album art and lyrics together, level with the player's display (9.2)
- **Date:** phase 9.2, after the first real use. **Status:** accepted; amends ADR-0040 and ADR-0041.
- **Problem.** With the equaliser, playlist, library and lyrics (stacked under the player) the window came to ~1 400 px, while the column to the right of the stack held only the album art and was empty below it.
- **Decision.** The lyrics go **in that column, under the album art, and take all the height that is left**: they add nothing to the window's height. `sideWidth` is 220 px (album art alone, as in 9.1) or 280 px (lyrics shown: ~240 px of text, two lines for a long verse); `sideShown` replaces the album art's own test. The module has a `side` shape like `AlbumArtModule`: its `height` is given by `Main.qml` (`parent.height - y`, so its panel ends where the stack's last panel does and it follows a window made taller by hand), never less than `minListHeight` (120 px of list). `sideNeeded` = the album art + the least lyrics; `sideExtra` (was `albumArtExtra`) = what that lacks of the stack's height, so the player alone with both is 542 px (274 + 268) and nothing else in the height rules changed. The lyrics left the dock (`lyricsExtra`, the dock heights and the module-area height are gone from `Main.qml`; the id stays in `moduleOrder`, like `albumart`). Detached: unchanged, a window of its own (stretchable).
- **The column is level with the player's display.** Its top is `player.y + player.zoneY("display") − strip height`: the *frame* of the first module (the cover) starts at the same y as the clock's frame (70 px in the default skin; before, it sat ~8 px higher, level with the strip — seen on a screenshot). It follows a skin that moves the display. Measured offscreen: display top 70 = cover frame top 70; the lyrics panel's bottom 1 210 = the library's bottom 1 210 in a 1 218 px window.
- **The cover stops growing at 200 px and is centred** (a 280 px column would make it 248 px and eat the lyrics' height).
- **The player's buttons no longer overlap.** The extra "lyrics" button made the transport and the module row meet at the old default width (520): `PlayerModule.minimumWidth` (their widths + margins; the larger of the two when a skin stacks them) now gives the window's minimum (`playerMinWidth`, ≥ 360, re-applied when a skin changes it) and the default width (≥ 520) — 584 px with the default skin. A remembered narrower window is widened to it.
- **Checks:** `tst_lyricsmodule.qml` (+4: fills the height it is given, minimum list, shaded strip, readable wrapped lines), `tst_albumartmodule.qml` (+1: the cover stops at 200 px, centred); the real application offscreen, five arrangements: all modules (1 218 px), player + album art + lyrics (542), lyrics alone (274 — the 154 px list fits in the player's own height), album art alone (342, 740 wide), lyrics rolled up.

## ADR-0043 — Online lookup of lyrics and covers: opt-in, what is sent, where, how it is kept (9.3)
- **Date:** phase 9.3. **Status:** accepted.
- **Off, twice, until the user says yes.** "Everything works offline; no network request without consent" (the brief) is the rule, so the lookup is two separate switches, `Settings.onlineLyrics` and `Settings.onlineCovers` (`online/lyrics`, `online/covers` in `pulse.ini`), **off on a fresh installation**; anything in the file that is not a clean `true` reads as off. They are turned on only from **Options ▸ Online lookup**, and turning one **on** first opens a dialog (`OnlineConsentDialog`) that says what is sent, to whom, when, and that the services see the user's Internet address; only its "Turn on" button writes the setting (Cancel, Escape, a click outside: nothing changes). Turning off needs no question. No first-run prompt: a feature nobody asked for does not interrupt anyone.
- **The network is reached from one place and only on request.** `pulse_online` (Qt Core + Network) holds everything: `OnlineLookup` (the requests and the reading of the answers, plain functions), `OnlineCache` (disk), `OnlineClient` (the only user of `QNetworkAccessManager`, made at its first request: an installation that never turns the lookup on never creates one). The client never decides to ask; the controllers do, and each checks its own switch (`onlineEnabled`) **and** that a view is looking (module shown and not rolled up, as for local lyrics). Both controllers cancel what is in flight when the switch goes off, the module is hidden or the track changes.
- **Services: LRCLIB for lyrics; MusicBrainz + Cover Art Archive for covers.** LRCLIB (`lrclib.net`): free, no account or key, serves synchronised (LRC) and plain lyrics, so the existing LRC reader does the rest. MusicBrainz (`musicbrainz.org`, release search) names the album's release; the Cover Art Archive (`coverartarchive.org`) hands over its front cover (`front-500`, redirected to archive.org). Chosen because they need no secret to ship in a GPL application and have published, public terms (a `User-Agent` that names the application, at most one request a second to MusicBrainz). Not chosen: services that need an account or an API key (a key cannot be shipped in a GPL application, and asking each user for one is too much for an optional feature), and scraping lyrics sites.
- **What is sent: the tags, nothing else.** Lyrics: `GET <lrclib>/api/search?track_name=…&artist_name=…` (title, artist — the length is used to *choose* among the answers, not sent; the album likewise). Covers: `release:"<album>" AND artist:"<album artist, else artist>"` to MusicBrainz, then the release's id to the Cover Art Archive. Values are percent-encoded one by one (a `+` would otherwise read as a space), the album is quoted and escaped inside the query (it cannot add a clause), the id is checked as a UUID before it goes into a URL. **Never**: a path, a file name, a folder, a hash of the file, a cookie, an identifier, the user's language — the test for this checks the headers on the wire (Qt adds `Accept-Language` from the locale by itself: found by that test, now fixed to `*`). `User-Agent: PULSE/<version> (<project URL>)`. A track is only looked up if it has the tags to ask with: lyrics need a title **and** an artist, a cover an album **and** an artist. The file's name is never turned into a search ("untagged" is said in the module).
- **Local always first, and only for what is missing.** Lyrics: the six local steps of ADR-0041 run first; the network is for a track where they found nothing. Cover: the track's own (tags, `cover.jpg`…) is looked for first; the online one is for a track without. The online cover **is only fetched for the Album Art module's current track**: the thumbnails of the playlist and library rows never trigger a request (that would be one per row). Once fetched it is a thumbnail in the cover store like any other.
- **One question per track, and not for a track that does not stay.** The lookup starts when the track has stayed loaded `kOnlineDelayMs` (800 ms): skipping through a list asks nothing. Answers are kept in `<cache>/pulse/online/` (`lyrics-<digest>.json`, `cover-<digest>.json`; the key is the artist / title / album / length, or the album artist / album, with case, accents and spacing set aside): **found = kept for good**; **"they do not have it" = kept 7 days (lyrics) / 30 days (covers)**, then asked again; **a failure (no network, 5xx, 429, rubbish) is never kept** and is retried the next time the module is shown. The cache is trimmed to 8 MiB at start-up; cover pictures are thumbnails in the cover cache and are trimmed with it (a cache entry whose thumbnail is gone is just a miss). Nothing in it is precious. The user's files are never written: no `.lrc` is saved next to the music.
- **What comes back is not trusted.** JSON ≤ 2 MiB, picture ≤ 8 MiB (the reply is aborted past the limit, not just refused), 15 s per request, redirects only to the same or a safer scheme, at most 5; at most 50 results are looked at. Lyrics are taken only when the **title and artist are the same** (case / accents set aside) **and the length is within 3 s** of the track's (when both are known), preferring synchronised ones, then the same album: a search is fuzzy, and the lyrics of another song, or of a live version, are worse than none. A release is taken only with a MusicBrainz score ≥ 80 **and** the same title; up to 3 are tried for a front cover. The picture is decoded and scaled by the cover store with the same limits as any cover (40 Mpx, aspect, size) on a thread of its own, and only a thumbnail we wrote is ever shown (`file:` URL of a file in our cache); the cache entry holds a bare file name, never a path. Instrumental entries and entries without text are skipped. The lyrics text then goes through the same LRC / plain readers as a local file (same bounds).
- **MusicBrainz's rate limit** is kept by the client: each cover search takes the next free slot, 1.1 s after the previous one, whatever asked and whenever (tested with three searches at once).
- **UI.** Options ▸ Online lookup ▸ Lyrics (LRCLIB) / Covers (MusicBrainz), each a checkable item. Lyrics module: "Looking for the lyrics online…" while it waits / asks; then the lyrics with the footer "Synchronized · online (LRCLIB)", or "No lyrics found" + "Not found online either." / "The online service could not be reached." / "needs a title and an artist"; with the lookup off, the empty state's hint points to the menu. Album Art module: the online cover fills the frame of a track without one (`CoverImage.fallback`; the file's own cover always wins); the empty frame says "Looking for the cover online…" / "…could not be reached" / "…no album tag…". French translations added.
- **Not done (and why):** no per-track "search now" button and no choosing among several answers (automatic and strict instead); no online covers in lists, the library or the future MPRIS metadata (only the Album Art module asks; a cover fetched stays in the cover cache and could be offered by 10.2 without a new request: `OnlineCache::cover` + `CoverStore::pathOfThumbnail`); no saving online lyrics or covers into the user's files or folders; no "clear the online cache" command (delete the folder); no proxy or timeout settings (Qt's system proxy applies); no per-service endpoint setting (the base URLs are a constructor argument, for tests only: an environment variable or a setting that redirects requests would be one more thing to trust); no re-asking consent when the services or what is sent change (a change to `OnlineLookup` that sends more must change the dialog and rename the setting); no lyrics-by-fingerprint. Instrumental tracks are not told apart from "none".
- **Checks:** `test_online` (41: what is asked — tidying, what can be searched, keys, URL contents and encoding, the quoted MusicBrainz query, the UUID check, the `User-Agent`; how answers are read — preferences, other recording / other song, instrumentals, rubbish, huge answers, 5 000-entry lists, releases by score and title; the cache — found for good, "none" with its date, failures not kept, 8 kinds of damaged entry, covers, a thumbnail name that is a path, trim; the client against a web server on this machine — headers on the wire, 404 / `[]` / 5xx / 429 / HTML / empty, oversize bodies, a stuck server, a closed port, nothing sent for a query that cannot be searched, cancellation, redirect to a picture, second release when the first has no cover, MusicBrainz spacing, destruction in flight), `test_onlinecontrollers` (26: off by default and without the service nothing is sent, local first, fetched / kept / not asked again, skipping, "none" kept, failure retried, untagged, hidden module gives up, switch off, track change gives up the request, destroyed while asking ×20; covers the same, a trimmed thumbnail, an unusable picture), `test_settings` (+1: off by default, each on its own, rubbish reads as off), QML (`tst_onlineconsentdialog` 4, `tst_playeractions` +2, `tst_lyricsmodule` +4, `tst_albumartmodule` +4); ASan + UBSan clean ×3 on `test_online`, `test_onlinecontrollers`, `test_settings`, `test_cover`; the real application offscreen against a local server (4 requests for a tagged track — search, release, cover, picture — none for an untagged one, none once the switches went off; headers: `User-Agent` and `Accept-Language: *` only, no cookie), the cover and the synchronised lyrics shown.

## ADR-0044 — Big Clock and Waveform Seeker: in the stack, a waveform decoded on demand, peaks (9.4)
- **Date:** phase 9.4. **Status:** accepted.
- **Both are full-width modules of the stack, not of the side column.** The side column (ADR-0040 / 0042) is 220–280 px wide and exists to hold tall, narrow things (a cover, a list of lines). A seek surface wants width (a pixel of a 500 px strip is half a second of a four-minute track; of a 220 px strip, a second), and a clock reads well at any width. So `bigclock` and `waveform` join `equalizer`, `playlist` and `library` in `ModuleDock` (`heights` gains their two entries, `Main.qml` their two instances, `moduleArea` and `stackExtra` their heights): draggable to reorder, a window each in the detached layout (`DetachedWindow`, not stretchable: only the width follows the window). Their ids are appended to `defaultModuleOrder`, which is also what `Settings.placementKeys` is made of, so no other list had to learn them; a `pulse.ini` written before has them appended last (`sanitizedModuleOrder`). **Hidden by default**, like the other modules since 9.1: the stack is ~1 200 px tall with everything open, and these two add 132 + 125 px.
- **No button in the player.** The module row of the player is already full and the window's minimum width already had to be raised to 584 px for the lyrics button (ADR-0042). View ▸ Big clock (Alt+B) / Waveform (Alt+W), "Roll up …", the shortcuts dialog and each module's own strip are the way in.
- **The Big Clock is the player's counter, made big.** Same text (`DisplayFormat.clock`: truncated seconds so it never runs ahead of the sound, remaining time rounded up, `--:--` without a length) and **the same setting** (`Settings.showRemainingTime`): two counters that disagree about "elapsed or remaining" would be a bug, not a feature. It has no timer of its own (it follows `PlayerController.position`), so a hidden or rolled-up clock costs nothing. The digits are 64 px, shrunk (`Text.Fit`) when the window is narrow; the panel is the button (Tab, Enter / Space, `Accessible.Button`). `DigitalClock` (the player's) was not reused: it is a 32 px control tied to the player's `State` enum, and the module's own 30 lines kept its QML test free of a controller stand-in. *Not done:* a wall clock (time of day) — the module is about the track, and a second meaning would need a setting.
- **The waveform is decoded, once, on demand.** Nothing in the player knows a track's loudness ahead of time, so `audio::analyzeWaveform` reads the file end to end with the normal decoder (`openDecoder`: every format the player plays, `file` protocol only) **at 8 kHz** — peaks need nothing more, and the decoder resamples for free — and keeps the largest absolute sample (either channel) of each 256-frame (32 ms) block. The blocks are cut into **at most 2 000 slices** (max of each, never more slices than blocks, normalised so the loudest is 1): 2 000 is more than a screen needs and small enough to be a plain JS list in QML. The cut is made on the frames **actually decoded**, not on `totalFrames()`: a VBR MP3 whose header estimates the length badly would otherwise shift the picture. A file longer than 4 h is refused (a radio recording must not hold a thread for minutes), a cancel flag is read between two reads.
- **Peak, not RMS.** Peaks are what a seek bar needs (where is the loud part, where is the silence) and are cheap. A heavily compressed track therefore looks "full"; RMS or a loudness curve would be a later refinement (a new column in the same reduction), not a new pipeline.
- **Only while the module is shown.** Like the lyrics (ADR-0041), `WaveformController` decodes only while a view says it is looking (`Waveform.enabled` bound to `visible && !shaded`); hiding or rolling up the module **gives up** an analysis in progress (the job is told to stop; its answer, generation-stamped, would be dropped anyway) and it starts again when the module comes back. One thread, one track at a time; changing track clears the picture at once and stops the job. The controller waits for its pool in its destructor (tested: destroyed while analysing ×20).
- **Kept in memory, by path, 8 of them; nothing on disk.** Going back to a track, or hiding and showing the module, is instant. A disk cache would need a key that survives edits (path + size + mtime), an eviction policy and a place in the cache folder's size budget for something that takes a fraction of a second to recompute; the in-memory key is the path alone (a file rewritten in place is seen again after `reload()` or a restart — documented). 
- **The view is C++ and does not repaint while the track plays.** `WaveformView` is one scene-graph node (flat colour, triangles, 16-bit indices: at most 8 000 bars, 4 vertices each) rebuilt only when the peaks, the colour or the size change; `layoutWaveformBars` is a pure function (bars 2 px + 1 px gap spread over the whole width, never more than there are peaks, each at least 1 px so silence is a line, NaN / ±inf / negative peaks tolerated). The module stacks **two** views — the whole picture in the muted colour, and over it the same picture in the accent colour inside an `Item { clip: true }` as wide as the played fraction — so what moves with the track is a width, not a mesh.
- **Seeking is the seek bar's gesture.** Pressing grabs the playhead, which follows the pointer (and is held inside the picture when the pointer leaves it); the player goes on where it was and **the seek is made on release** (a drag across a track must not make the audio engine seek forty times); a plain click is a press and a release at the same point. A bubble shows the time under the pointer. Left / Right already seek (bare-key shortcuts), so the picture takes no key of its own; for assistive technology it is an `Accessible.Slider` with the position as its description and increase / decrease by the shortcuts' 5 s.
- **Not done (and why):** a waveform in the mini-player (no modules there, like every module); a waveform for streams (the player has no network source); a progress bar for the analysis (the module says "Analysing the track…"; the longest realistic file is seconds); zooming (the picture is the whole track by design); a button in the player (above).
- **Checks:** `test_waveform` (the reduction on its own — every block counted exactly once whatever the blocks-to-slices ratio, normalisation, silence without NaN; WAV files written by the test — a quiet half then a loud one, the decoded duration, a silent track, a 0.1 s track, 8 kHz; the seven format fixtures; five kinds of non-audio; cancelling before and during a ten-minute file; the bar layout including hostile numbers and the 16-bit cap), `test_waveformcontroller` (13: states, nothing without a view, stale answers, hidden while analysing, the cache and its bound, `reload`, destroyed while analysing), the two QML module tests, `test_settings` (+1 and the order of seven); ASan + UBSan ×3; the real application offscreen (375 slices for a 12 s file, 584 × 531 window = 274 + 132 + 125, the playhead and the clock after a seek, rolled-up module stops the decoding, hiding the clock gives its height back). **The bars themselves were not seen drawn**: Qt's software backend (the only one offscreen) does not draw geometry nodes; `viewDrawsBarsOnScreen` runs on a real display only, like the spectrum view's.

## ADR-0045 — The notification-area icon: our own StatusNotifierItem on Linux, Qt Labs on Windows, and a rule that never hides a window it cannot bring back (10.1)
- **Date:** phase 10.1. **Status:** accepted.
- **Qt's tray icon was tried first and does not work for this program on Linux.** Three ways in Qt, three dead ends, found by running the real application against a fake desktop on a private D-Bus session: (1) `QSystemTrayIcon` needs Qt Widgets and a `QApplication` (PULSE is a pure Qt Quick `QGuiApplication`); (2) Qt Labs Platform's `SystemTrayIcon` asks the **platform theme** for an implementation, and the theme PULSE forces on Linux (`xdgdesktopportal`, so that file dialogs are the desktop's own and multi-select works; see `main.cpp`) makes none: "No native SystemTrayIcon implementation available", no request ever reaches the bus; (3) with the KDE theme the icon exists but is made by KDE's `KStatusNotifierItem`, which builds a `QMenu`, and **aborts** ("cannot create a QWidget without QApplication"). Giving up the portal theme would lose the file dialogs; going to `QApplication` would add Qt Widgets for one icon.
- **So the icon is served by PULSE itself, over Qt D-Bus.** `platform::StatusNotifierItem` (`src/platform/linux/`, Qt D-Bus only, no Widgets, no private Qt API): the `org.kde.StatusNotifierItem` interface at `/StatusNotifierItem` (identity, tooltip, icon at 16 / 22 / 24 / 32 / 48 / 64 px as ARGB bytes, `Activate` = click, `SecondaryActivate` = middle click) and the menu over `com.canonical.dbusmenu` at `/MenuBar` (version 3: `GetLayout`, `GetGroupProperties`, `GetProperty`, `Event`, `EventGroup`, `AboutToShow(Group)`, `LayoutUpdated`). That is what KDE Plasma, GNOME's AppIndicator extension, Xfce and Cinnamon show. `ItemIsMenu` is false: a click is PULSE's (show / hide), the right click is the panel's, opening our menu. D-Bus work is **asynchronous** (a panel that is slow or missing never blocks the UI thread) and the only blocking call is to the bus daemon itself.
- **Availability is the watcher with a host.** The item is `available()` when `org.kde.StatusNotifierWatcher` is on the bus **and** says `IsStatusNotifierHostRegistered`; it re-checks when the watcher or a host comes or goes, and registers (again) whenever it becomes available: a restarted Plasma panel brings the icon back by itself. Hiding the icon takes the service off the bus (a `Passive` item would stay in Plasma's hidden-icons popup). Menu labels are sent as plain text (`_`, the mnemonic marker of dbusmenu, doubled).
- **Windows keeps Qt's own:** Qt Labs Platform's `SystemTrayIcon` (`TrayBackendWindows.qml`, loaded only there through a `Loader`; its QML file is only built on Windows, so no other platform needs the Labs module), behind the same properties as the C++ `SystemTray` element, so `TrayIcon.qml` (the menu, written once) does not care which. The Windows theme provides the native icon and menu.
- **The rule that matters is in C++ and tested: `Tray` (`TrayController`).** A hidden window is only acceptable if something can bring it back. So: the window is hidden **only while the icon is really there** (`iconShown` = the user wants it **and** the desktop has a notification area); if the icon goes (turned off in the menu, the panel crashed, no panel at all) the window **comes back at once**; "close hides the window" (`closeToTray`) **only applies in the same case**: on a desktop without a notification area the close button still quits; `QGuiApplication::quitOnLastWindowClosed` is kept off exactly while windows are hidden or a close would hide them, and put back as it was otherwise; and when the session is ending (`commitDataRequest`) a close is a close, never refused. `Main.qml` binds `visible` to `!Tray.windowHidden` (the detached module windows follow), refuses the close and hides when `Tray.closeRequested()`, and `Quit` (File menu, the icon's menu) sets `quitting` first so that the quit is not itself taken for a close.
- **Defaults: the icon on, close-to-tray off** (`tray/icon`, `tray/closeToTray`; Options ▸ Notification area). An icon is what users expect of a player and costs nothing; turning the close button into "hide" is a behaviour change a user must choose (the spec says "option"), and a program that does not quit when asked is how people end up with a music player still running after logout.
- **Menu:** the track (greyed), Play / Pause (follows the state), Previous, Next, Show / Hide PULSE (follows the window), Quit. Click = show / hide, middle click = play / pause (both from the item, not from the menu). The tooltip is "Artist — Title" or "PULSE". The icon is `resources/icons/app/pulse.png` (128 px, drawn by `make_icon.py`: the default skin's violet-to-cyan accent and a white pulse line; readable on light and dark panels, so no theme-coloured variant).
- **Not done (and why):** no "minimize to tray" (only closing: minimized-state events are unreliable on Wayland, and the spec asks for "close = hide"); no start-hidden option, no notifications on track change and no `showMessage` (10.4); no scroll on the icon for the volume (`Scroll` is accepted and ignored); no tray on macOS (not a target); the portal theme still forced on Linux: if Qt makes it provide a tray icon the C++ item could go, but the item does not depend on the theme either way; the logout case on Wayland is Qt's `commitDataRequest` only (X11 session managers, Windows): a compositor that asks windows to close one by one is seen as a user closing the window.
- **Checks:** `test_traycontroller` (13: nothing hidden without the icon / without a notification area / without the option, toggle, "show" raising the window, close quits unless icon + option, close hides, the icon going back brings the window back — switched off or panel gone, the option turned off while hidden, `quitOnLastWindowClosed` in step and put back when the controller goes, a closing session never refused, quit passed on, one `changed` per change); `test_statusnotifieritem` (16, on a **private session bus** with a fake watcher and a fake panel in the same process, all calls asynchronous: no watcher / watcher without host / watcher with host, registration only while shown, a watcher that comes back is told again, the service leaves the bus when hidden, the host going away, identity and tooltip read through `GetAll`, the icon at six sizes in ARGB byte order, the whole menu through `GetLayout` / `GetGroupProperties` / `GetProperty`, labels written as is, `Event` clicked / hovered / unknown ids, `Activate` / `SecondaryActivate`, revision bumped only on a real change, any order of calls); `test_settings` (+1); QML `tst_trayicon` (10: the menu order, play / pause following the state, the track entry and tooltip, each entry's action, an unknown id, the click and the middle click, availability reported to `Tray`), `tst_traybackendwindows` (3: the Labs backend loads, rebuilds its menu from `items`, turns the shell's reasons into signals), `tst_playeractions` (+1: the two Options entries); and **the real application** offscreen on a private session bus against a fake StatusNotifierWatcher + panel (a script that registers the watcher, reads the item's properties and menu, clicks): the item registered itself under the portal theme, six icon sizes, tooltip = the playing track, the menu rebuilt as the player pauses and plays, `Activate` hides then shows the window, menu "Hide / Show PULSE", "Pause", middle click plays, a close with "close hides" leaves the program running with the window hidden, a click on the icon brings it back and "Quit" ends it with exit code 0; a close without the option ends it; **a close with the option but no panel on the bus ends it too**.

## ADR-0046 — The desktop's media controls: a neutral `MediaSession`, MPRIS2 served over Qt D-Bus, and a cover that never makes a request (10.2)
- **Date:** phase 10.2. **Status:** accepted.
- **Three pieces, so that Windows (10.3) only adds one.** `platform::MediaSession` (`src/platform/MediaSession.h`, every platform) is the operating system's view of a player: *push* a `MediaSessionState` (track with its tags, cover file, length; playback state; repeat; shuffle; volume; what can be done), the position, and "the position jumped"; *receive* requests as signals (play, pause, next, seek by an offset, go to a position of a track, volume, repeat, shuffle, open a file, raise, quit). `platform::MprisService` (Linux) is its MPRIS2 implementation; SMTC will be the Windows one. `ui::MediaSessionController` (neutral, no QML) is the only thing that knows the player: it turns the state into a `MediaSessionState` and the requests into player commands. So the mapping rules (what a seek past the end means, which positions are refused…) are written, and tested, once, against a fake session without a bus.
- **MPRIS2 is served by us over Qt D-Bus, like the tray (ADR-0045).** Two `QDBusAbstractAdaptor`s on one object at `/org/mpris/MediaPlayer2`: `org.mpris.MediaPlayer2` (identity, `DesktopEntry`, `CanQuit` / `CanRaise`, `Raise`, `Quit`, the `file` scheme and the audio MIME types) and `org.mpris.MediaPlayer2.Player` (everything in the standard except the track list, full screen and a rate other than 1). The bus name is `org.mpris.MediaPlayer2.pulse`; if a PULSE already owns it, `….pulse.instance<pid>` (what the standard prescribes for a second copy). `PropertiesChanged` is sent **by hand with only the properties that differ** (the old state is compared with the new one, field by field) and **never for `Position`** (the standard: clients read it and extrapolate); a jump is `Seeked`, from `PlayerController::seeked` (new: `seek()` is also what "previous" does near the start, so it covers that). `Metadata` has the standard types (`mpris:trackid` an object path — `/org/pulse/Track/<n>`, a counter that changes with the loaded file —, `mpris:length` an `int64`, `xesam:artist` a list of strings, `xesam:trackNumber` an `int32`, URLs fully encoded); a key whose value is unknown is left out rather than sent empty; with no track it is just `NoTrack`.
- **A request is only a request.** The service never changes the state it reports from a method call: it emits a signal, the controller calls the player, and the state that follows is what the player did (and the desktop learns it by `PropertiesChanged`). Writing `Volume`, `Shuffle`, `LoopStatus` goes the same way; `Rate` is accepted and ignored (`MinimumRate` = `MaximumRate` = 1). Requests that do not fit are dropped: `SetPosition` for a track that is no longer the loaded one (that is what the track id is for) or outside it, `Seek` with nothing loaded; `Seek` before the start goes to 0 and **past the end goes to the next track** (the standard).
- **`OpenUri` is the one request that makes PULSE read a file because a program asked.** It is restricted to what a user could drop on the window: a **local file** (`file:///…` or `file://localhost/…`; no other host, no other scheme, not a folder) that **exists** and has an **audio extension** (`openMedia(…, audioOnly = true)`); it replaces the queue and plays (the same as opening a file from the command line). Any process of the user's session can already play files by running a command, so this is not a new capability, but it is kept as narrow as the player's own drops.
- **The cover is found off the UI thread and never asked for.** Resolving a cover reads tags: the controller publishes the track at once and the picture a moment later (a second `PropertiesChanged` for `Metadata`), from a one-thread pool, the answer dropped if the track changed meanwhile. It is the track's own cover (`CoverStore::thumbnailFile`: tags, `cover.jpg`…, a 320 px thumbnail in the cache); if there is none **and the user allowed online covers**, the cover that the Album Art module already fetched, **read from the answers cache only** (`OnlineCache::cover` + `CoverStore::pathOfThumbnail`; the client is not even given to the controller). So the desktop never causes a network request, and with online covers off the cache is not read at all. When the Album Art module fetches one later (`OnlineCover.changed`) the controller looks again.
- **No setting.** MPRIS is local, announces nothing that the window does not show, and disappears with the session bus (`active()` false; the log says so; the player is unaffected, checked with the real application on an unreachable bus). A "turn it off" option would be one more thing to explain; if someone needs it (a media widget that misbehaves) it is a boolean in `Settings` and an `if` in `main.cpp`.
- **Not done (and why):** the `TrackList` and `Playlists` interfaces (PULSE's queue is the playlist module's business and no common client needs it); full screen; playback rates; `xesam:asText` (lyrics are only looked for while the Lyrics module is shown: publishing them would make the desktop a reason to look); `xesam:contentCreated` and the other optional `xesam` keys; a `DesktopEntry` that is right today (it is `pulse` until the package of 11.3 has a real `.desktop` file); a key that the desktop could use to ask for the cover at another size (the thumbnail is 320 px).
- **Checks:** `test_mprisservice` (16 cases, on a private session bus, the desktop played by a second connection: the name and the instance fallback and the name given back, the root interface, an empty state, the types and keys of `Metadata`, only changes announced, `Position` and `Seeked`, the nine methods, `SetPosition` by track path, `OpenUri` with eight kinds of address, the three writable properties, `Rate`); `test_mediasessioncontroller` (21 cases: the fake session, the real player on the null audio backend: tags, no-tag fallback, state, what the queue allows, one publication per track change, the ids, position and `Seeked`, covers — own, folder, online-but-kept only when allowed, never another track's —, every request and every refusal); ASan + UBSan ×3; and the real application offscreen on a private bus against a Python "media widget" (40 checks: play / pause / seek / position / next / previous / volume / shuffle / loop / stop / open / raise / quit, a cover that arrives and is a real picture, and a clean exit through `Quit`), then again on an unreachable bus (starts, plays, logs that MPRIS is off). **Not seen: a real Plasma / GNOME media widget, KDE Connect, the media keys** (10.4), Windows.

## ADR-0047 — The Windows media controls: SMTC behind the same `MediaSession`, rules in portable code, a thin C++/WinRT layer (10.3)
- **Date:** phase 10.3. **Status:** accepted (Windows side written but not run: the development machine is Linux; the Windows CI leg compiles it, a hand check on Windows 11 is what validates it).
- **Same interface, one more piece.** `SmtcSession` implements `platform::MediaSession` (ADR-0046) so `MediaSessionController` is unchanged: only `main.cpp` picks the implementation (`PULSE_PLATFORM_MPRIS` or `PULSE_PLATFORM_SMTC`). Raise / quit / volume have no SMTC counterpart and are never emitted (Windows has its own volume mixer and the media flyout never raises a window).
- **Three layers, and the rules are in the portable one.** `SmtcSession` (every platform, tested) turns a `MediaSessionState` into an `SmtcDisplay` + `SmtcTimeline` and the buttons into requests; it talks to an abstract `SmtcBackend` (what to set, what the user pressed). `WinrtSmtcBackend` (Qt, Windows) is the backend: it owns the window handle and re-posts Windows' callbacks to the GUI thread. `winsmtc::Controls` (`WinrtSmtc.cpp`, **no Qt include at all**) is the only code that touches C++/WinRT. Why the last split: Qt's keyword macros and the WinRT headers share one translation unit badly, and the code cannot be compiled here — keeping the WinRT file to the standard library and the Windows SDK leaves the fewest ways for it to fail. The test is on `SmtcSession` with a fake backend, which is the only part with decisions in it.
- **SMTC through the window's handle (`ISystemMediaTransportControlsInterop::GetForWindow`), not a `MediaPlayer`.** The `MediaPlayer` route would build a whole playback object to get a controls object. The handle is the main window's, taken once it is visible (`winId()` would create the native window early) and taken again if Qt gave the window a new one. Until then `available()` is false and what is set is kept and applied at binding.
- **Callbacks come from another thread.** Windows raises the events on a thread of its own: each is posted to the application object (`QMetaObject::invokeMethod`, queued) with a `QPointer` to the backend checked on the GUI thread, so an event that arrives while the backend is being destroyed is dropped. The event revokers are released before anything they point to.
- **The slider is told sparingly.** While the status is `Playing`, Windows moves the slider by itself from the last position it was given. So the position is sent when the track, the play state, the length or seekability change, on a seek, and when it is more than 2 s from what that extrapolation says (a stall, a jump we were not told about); not on every tick (it would make the slider stutter and cost a call into Windows 30 times a second). A track change restarts it at 0 before the player says where it is. No seekability: `MaxSeekTime` = 0.
- **Display.** `Closed` (and `IsEnabled` false) when nothing is loaded, so PULSE leaves the flyout; else `Music` type with title, one artist string (SMTC has no list: the artists joined by ", "), album, album artist, genres, track number, status, repeat (`None` / `Track` / `List`) and shuffle. Stop is offered only when there is something to stop; fast forward and rewind are off (no meaning for a seek-less step). The type is set before the properties (setting it clears them), and the whole display is re-sent when only the cover arrives (the cover is found on a thread of its own, as for MPRIS).
- **The cover is a `file:///` URL of a thumbnail the cover store already made**, given to `RandomAccessStreamReference::CreateFromUri` (no file read on our side, no `StorageFile` — which would have needed a blocking async wait). Same rule as MPRIS: a cover fetched online is offered only if it is already in the cache; the media flyout never causes a request.
- **Every Windows call is allowed to fail.** `setDisplay` / `setTimeline` are `noexcept` and swallow `winrt::hresult_error`; a failed `attach` leaves `available()` false and the player works without the controls (same stance as the tray and MPRIS).
- **Not done (and why):** an **AppUserModelID** (the flyout's application name and icon come from it; without one Windows uses what it can find about the executable. Setting a process AUMID here would also detach the taskbar button from a pinned shortcut that has none — it belongs with the shortcut and the installer of 11.3); no fast-forward / rewind / record / channel buttons; no volume; no lock-screen specifics (the same session serves it); no thumbnail for a track without a cover (Windows shows its own glyph); no `MediaPlayer` fallback if `GetForWindow` is refused.
- **Checks:** `test_smtcsession` (26 cases on a fake backend, on every platform: active, empty state = Closed with nothing enabled, field mapping, the three playback states and Stop, track-number clamp, encoded cover URL, the same state sent once, a late cover re-sent without a slider update, slider contents / clamping / seekability, no update while playing on with the clock, update past the drift, a paused player never extrapolates, a seek always sent, pause / resume, new track restarts at 0, closing clears, the five buttons, a slider move carries the loaded track's id and is dropped with nothing loaded, repeat / shuffle pass through, a request alone sends nothing); `WinrtSmtcBackend.cpp` compiled with the Linux toolchain (`-fsyntax-only -Wall -Wextra -Werror`) as a check of its Qt side. **Not seen: the C++/WinRT file compiled, a real flyout, the lock screen, the media keys, a Bluetooth headset, the cover in the flyout, the slider.**

## ADR-0048 — One instance, files from the desktop, a notification per track; and what was left out (10.4)
- **Date:** phase 10.4. **Status:** accepted (Linux side run here; the Windows side compiles in the same code but was not run on Windows).
- **One PULSE per user (`platform::SingleInstance`, `src/platform/`).** The first launch listens on a local socket (`QLocalServer`, `UserAccessOption`: a Unix socket named `pulse-<hash of $HOME>.sock` in `$XDG_RUNTIME_DIR`, or `/tmp` when that path would not fit the 108 bytes of a socket address; a named pipe on Windows). A later launch connects, sends **one line of JSON** (`v`, `directory`, `enqueue`, `arguments`), waits for `ok`, and exits with status 0. The running instance shows its window and applies the request. The decision and the socket are made in **one blocking `acquire()` called before anything else is created** (settings, player, window) and under a **`QLockFile`**, so two launches at the same instant cannot both find the socket missing and both make it, and a **stale socket** (a crash) is told from a live one by trying to connect to it (`removeServer` only after the connection failed, with the lock held). The request is validated on the receiving side (version, types, at most 100 000 arguments, at most 4 MiB, a line within 5 s): anything else is refused and delivered to nobody. **If the check cannot be settled** (no lock, no socket, an instance that does not answer within 5 s) **the launch simply runs on its own**, as before this phase: an instance check that stops the program from starting is worse than two windows. `--new-instance` skips the check on purpose (to compare two builds, to debug); MPRIS names the second one `….pulse.instance<pid>` (ADR-0046).
- **`--enqueue` / `-e`.** Files named on the command line **replace** the playlist and start playing (5.2), unless `--enqueue` is given: they are then **appended** (and start playing only if the player was idle: `addMedia`). `LaunchHandler` (`ui`, no QML) applies a `LaunchRequest` to the player, for this launch's own command line and for a forwarded one alike, and says `showRequested` — **except for an `--enqueue` with files**, which is a background action ("Add to PULSE" of a launcher) and must not steal the focus. A bare second launch, or one with nothing the player can open, only shows the window and leaves the playlist alone. Under Wayland the compositor may refuse to bring a window to the front without an activation token from the new launch; PULSE does not forward one (the window is shown, the task-bar entry may only flash).
- **Associations of files (Linux): a `.desktop` file** (`resources/linux/org.pulseplayer.Pulse.desktop`, installed with the binary and the icon by `cmake --install`): `Exec=pulse %U`, `MimeType=` the audio types and the playlists the player reads, an **"Add to the PULSE playlist" action** (`--enqueue %U`), `SingleMainWindow=true`. Its name is the application id (ADR-0005): `QGuiApplication::setDesktopFileName` is now set to it (Wayland's app id, so the window gets the icon and the name), and **the MPRIS `DesktopEntry` is the same** (it said `pulse` "until the package of 11.3": settled). `test_desktopfile` fails if an extension the player plays (`audioExtensions()`) has a type the file does not list: it caught four on its first run (Speex, AIFC, DSF, DFF). The `.desktop` file is checked with `desktop-file-validate`. **Windows**: no registration yet — the associations belong to the installer (11.3: `HKCU\Software\Classes` / the Default Apps capabilities); "Open with PULSE" already works, since the shell passes the paths as arguments and the single instance takes them.
- **Media keys: nothing new, on purpose.** The multimedia keys, a headset's buttons and the lock screen already reach PULSE through MPRIS (Linux: Plasma, GNOME, `playerctl`…) and SMTC (Windows), which are the desktop's own routing: a second path inside the process (Qt's `Key_MediaPlay` in the window, or a global key grab) would fire **twice** on a desktop that does both, and was not testable here. **User-defined global shortcuts are not done** (see below).
- **A notification when the track changes, off by default** (`Settings.trackNotifications`, `notifications/trackChange`; Options ▸ Notification area ▸ "Notify when the track changes"). `ui::TrackNotifier` (QML singleton, rules only) reads the **same state the media controls get** (`MediaSessionController::published`) and decides: enabled, a **new** track (a new id: not a pause, a resume, a seek or the cover arriving) that is **playing**, and **the application is not the active one** (`QGuiApplication::applicationState`; there is no point in announcing what is on screen). It waits 300 ms so the cover — found a moment after the track — goes with it; a track that pauses or changes within that time is not announced, the last of a quick run is. Linux: `platform::DesktopNotifier` — `org.freedesktop.Notifications` over Qt D-Bus, every call asynchronous, **each notification replaces the previous one** (`replaces_id`), the cover as `image-path`, `desktop-entry`, low urgency, `suppress-sound`, a 5 s timeout; the body is escaped as markup **only if the server declares `body-markup`** (read once with `GetCapabilities`); no session bus or no server is silently nothing. Windows: a message of the tray icon (`TrayBackendWindows.notify` → `showMessage`; Windows shows it as a toast), so it needs the icon; a real toast needs an AppUserModelID (ADR-0047), which is 11.3.
- **Not done (and why):** **user-configurable global shortcuts — postponed until after phase 11 (decided with the user)** (a key combination that works while PULSE is in the background): on Wayland they exist only through the `org.freedesktop.portal.GlobalShortcuts` portal (an interactive binding step the desktop owns, not available everywhere), on X11 and Windows through key grabs that need a settings screen for the bindings — a feature of its own, and the media keys are covered; **registration of the file types on Windows** (11.3, the installer); **an AppUserModelID** (11.3); `--enqueue` on Windows' "Open with"; forwarding a Wayland activation token; per-notification actions (Next / Pause buttons: the server's capabilities vary); a notification when PULSE is the active window; a `GetServerInformation` check.
- **Checks:** `test_singleinstance` (13: the request on the wire — accents, quotes, line breaks —, 10 kinds of non-request refused, the first launch is the instance, a later launch is delivered and told so, an empty one too, six at once, the name freed when the instance goes, **a stale socket is not an instance**, a **stuck** instance does not stop a later launch, a malformed and an oversized request refused and delivered to nobody, a lock that cannot be had leaves the launch on its own, the default names), `test_launchhandler` (10: replace and play, relative paths from the launch directory, a folder, enqueue adds and starts an idle player, enqueue leaves a paused track alone, bare launch only shows, nothing openable, who shows the window and who does not), `test_tracknotifier` (13: new track, text, off, window in front, pause / resume / seek, a cover that comes later, paused / stopped, a loaded track started later, a quick run, a track that pauses before its turn, setting turned on mid-track, the same file after a stop, no artist / album), `test_desktopnotifier` (8, on a **private session bus with a fake server**: fields, replacement, markup only where understood, no picture = no `image-path`, a burst before the capabilities come = the last one, capabilities asked once, no server then a server, a server in error), `test_desktopfile` (4: its name and icon, `%U` and the action, every extension has a type, the playlists), `test_settings` +1, `tst_playeractions` +1, `tst_traybackendwindows` +1; the **real application** offscreen on a private bus with a fake notification server and two, then three launches: `--enqueue` from another folder (relative path) in 80 ms, a replacing launch, a bare launch, `--new-instance` a third process, the stale socket of a killed instance taken over, and **two notifications** (the second replacing the first, `&` and `<` in the title, the cover-less body `Artist\nAlbum`).

## ADR-0049 — Idle cost: the output device rests, fewer frames, freed memory handed back (11.1)
- **Date:** phase 11.1. **Status:** accepted (measured with the real application on KDE Wayland, release build, 48 kHz FLAC, volume 0; Windows not measured).
- **Measure first, in a real window.** Hors écran the Qt software renderer hides the cost (and `QT_QPA_PLATFORM=offscreen` has no vsync), so CPU was read from `/proc/<pid>/stat` per process and per thread on a real Wayland window, an isolated `HOME` / XDG tree and a private session bus, with `qt.scenegraph.time.renderloop` for the frame count. Figures vary by ±20 % from run to run (the cores clock down when the load is light: a lighter run can show *more* CPU time), so each state was sampled for 8-10 s after a settling time and repeated.
- **Findings (before → after).** Playing with the spectrum 7.0 % → 4.2-4.6 % (target < 5 %); playing with the spectrum off 8.7 % → 2.0 %; paused 2.3 % → 0.0 %; stopped 2.2 % → 0.1 %; minimised and playing 1.2 % (decoding + output, nothing drawn); no file loaded, 0.0 %. Start-up 0.52 s to "playing" (first frame at ≈ 0.25 s; target < 2 s). RSS 241 → 235 MB with the window up (PSS ≈ 115 MB: the rest is the shared graphics stack, `libLLVM` / Mesa alone are 50 MB); with 50 000 tracks 331 → 264 MB after a rescan.
- **Three causes, three fixes.** (1) **The spectrum drew faster than 60 fps**: a falling peak cap called `update()` from `updatePaintNode`, so the render loop repainted at the screen's refresh rate (≈ 100 fps on this screen) on top of the analysis' own frames. A cap now asks for its frame through a 16 ms timer, and only when no analysis is running (its frames already move the caps). (2) **A paused PULSE kept the sound device running** (the callback outputs silence, but the PipeWire / PulseAudio worker wakes for it: ≈ 1.5 % of a core) **and the decoder thread polled every 5 ms**. The device is now stopped 5 s after playback stopped (`AudioEngine::parkOutput`, timer in `PlayerController`) and started again by `play` / `seek` / `stop` / `load` (`ensureOutputRunning`, a few ms, only after a long pause: shorter ones never see it); the decoder sleeps 20 ms while playing and 100 ms when nothing drains the ring, with a wake-up predicate so that a seek or a quit is never missed. (3) **The position slider moved the window's content by a fraction of a pixel 30 times a second**: handle and fill are rounded to device pixels now.
- **Why park after a delay and not at once.** A pause / resume or a pause / seek gesture must stay instant (the restart is a few ms on PipeWire, more on some Bluetooth sinks); 5 s is longer than any such gesture and short enough that a forgotten pause costs nothing. Parked is not lost: `outputLost()` is false, and a failed restart (device gone while parked) shows as an ordinary lost output at the next refresh, which the existing recovery handles. Parking also lets PipeWire suspend the node (a laptop's battery, a Bluetooth sink going to sleep).
- **Memory.** After a scan the C library keeps what the scan freed (≈ 65 MB for 50 000 tracks, which look like a leak: RSS stays at the peak for the session). `core::releaseFreedMemory()` (`malloc_trim(0)`, glibc only, a few ms, 2 s after `LibraryScanner::finished` so that the queued results are consumed first) returns it. Found on the way: the first version did nothing (`__GLIBC__` is defined only once a libc header has been included).
- **Not done (and why).** No lower frame rate for the spectrum (the specification asks for 60 fps, and 4.2-4.6 % meets the budget); no slower position poll while minimised (the 30 Hz timer also detects the end of a track and costs ≈ 0.3 %); no change to the 50 MB of the graphics stack (not ours); no Windows measurement (the development machine is Linux: to be done on Windows 11 by hand, with `ma_device_stop` on WASAPI the thing to watch: the resume latency).
- **Checks:** `test_audioengine` +4 (park keeps pause / resume working, refused while playing, a seek flush is served while parked, `load` / `stop` work while parked, on the null backend), `test_playercontroller` +1 (rests after the delay, wakes on play and on seek), `tst_marqueetext` (3: scrolls only while running, keeps its place, a fitting text stays still; the `setPaused()` warning of phase 7.x is gone), `tst_pulseslider` +1 (the handle moves in whole pixels). ThreadSanitizer on `test_audioengine`, `test_gapless`, `test_playercontroller`, `test_outputdevice`: only the 2 known warnings of Qt's test watchdog thread. `test_equalizer` caught a real consequence of the slower decoder poll (its manual-mode engine is drained faster than real time): manual mode keeps the 5 ms wait.

## ADR-0050 — Accessibility: interface size, reduced motion, keyboard moves, contrast (11.2)
- **Date:** phase 11.2. **Status:** accepted (checked with the real application off screen on Linux at 100 / 125 / 150 / 200 %; Windows and the real KDE / X11 sessions are for the manual pass, `docs/QA.md`).
- **"Adjustable font size" is an interface size.** The layouts are fixed in device-independent pixels (rows, strips, buttons), so scaling only the fonts would clip text everywhere. `Settings.interfaceScale` (100, 125, 150, 175, 200 %, Options ▸ Interface size) sets Qt's own **`QT_SCALE_FACTOR`**, on top of the desktop's scale: text, icons and shapes grow together and stay sharp (icons are vectors rendered at the device ratio, the spectrum / waveform paint at it). Qt reads the factor **once, as the application object is made**, so a change is for the next start (the menu says so) and `main` reads the saved value from the preferences file *before* `QGuiApplication` (`Settings::savedInterfaceScale`: read-only, no `Settings` object yet). A `QT_SCALE_FACTOR` set by the user wins. Window sizes stay in logical pixels, so a window is as large in its own units and physically larger. Consequence: the full stack of modules (≈ 1400 px) no longer fits a 1080p screen at 200 % (it is 540 logical px high): hide or detach modules.
- **Reduced motion is a preference, not only a skin token.** `Settings.reduceMotion` (View ▸ Reduce animations) → `Theme.reduceMotion`, and `Theme.animationMs` answers 0 while it is on, which stops every transition that already read it (dialogs, menus, buttons, sliders, the glass colour). The slides of the stack (120 ms, hard-coded in `Main.qml`) read `Theme.reduceMotion` too. `MarqueeText` stops scrolling: a long title is cut with an ellipsis (its whole text stays the accessible name). **Not affected on purpose:** the spectrum / oscilloscope, which is the content of the player (View ▸ Visualization ▸ Off turns it off). The operating system's own "reduce motion" switch is not read (Qt 6 has no portable hook for it).
- **Contrast is tested.** `skins::contrastRatio` (WCAG 2) and `test_skincontrast`: for each shipped skin, on the opaque tint and on the recessed `insetTint` over it, over a white and over a black backdrop, `text`, `textMuted` and `danger` ≥ 4.5:1, `focusRing` and `accent` ≥ 3:1. Two real failures were fixed: `danger` of Glass Dark (4.35 → 5.03, `#EC5A5F`) and of Light (3.91 → 4.57, `#B72A29`; the token default and the skin template follow). The translucent `glassTint` is **not** guaranteed (it sits on a wallpaper nobody controls): it is only drawn while the compositor blurs what is behind, and "Reduce transparency" gives the opaque tint, which is what is tested.
- **Keyboard.** Audit of the real tab chain (`nextItemInFocusChain` from the window): every button, slider, list, field and the clock is a stop, in reading order, all with a name; the menus open with Alt + the underlined letter, Down / Up / Enter / Escape work inside (tested). New: a module's strip is a stop of its own where the module can move, and **Alt+↑ / Alt+↓** pass the module over its neighbour in the stack (`ModuleDock.step`, skipping hidden modules; the ADR-0028 "to do with 11.2"), **Alt+arrows** move a window by 16 px in the detached layout (Shift: that window only, not the ones docked to it) for the modules' strips and the player's title bar (`WindowGroup.nudge`: no snapping, since a step smaller than the snap distance would be pulled back; refused if the title strip would leave every screen). The keyboard focus ring of the playlist and library rows is 2 px (was 1). The keyboard list (F1) has a "Keyboard navigation" section.
- **A bug that was there since the French menus:** the French mnemonics `&Lecture` and `&Affichage` were Alt+L and Alt+A, which are also the shortcuts of the lyrics and album-art modules (Qt calls such a pair ambiguous and runs neither, so Alt+L / Alt+A did nothing in French). The French menus are now `Lec&ture`, `Aff&ichage`, `Ai&de` (Alt+F, T, O, I, D) and `test_mnemonics` reads both languages' menu titles and the `Alt+letter` shortcuts of `PlayerActions.qml` and fails on any collision.
- **A Qt trap found on the way.** A binding on `activeFocusOnTab` of an item stopped following its source once the item had had the focus (reproduced in a test bench); the strip's key area is a child that is switched **`enabled`** instead (a disabled item is skipped by Tab and cannot take the focus).
- **Not done (and why).** The waveform seeker and a lyric line are not tab stops (seeking has its keys, Left / Right, and the seeker answers the accessibility "increase / decrease" actions; a lyric line's click is a pointer shortcut for the same); Left / Right do not pass from one open menu to the next (Qt's menu bar leaves it to the pointer here; Alt + another letter goes there at once); no keyboard move of the player's window in the stacked layout (the window system's own: Alt+F7 on KDE); no high-contrast skin and no reading of the system's high-contrast mode (the shipped skins meet the numbers above; a user skin can too: `docs/SKINS.md`); no screen-reader pass (names, roles and descriptions are there, never heard through Orca or Narrator: manual); the interface size has no live preview.
- **Checks:** `test_settings` +3, `test_theme` +1, `test_skincontrast` (2 + the 4 shipped skins), `test_mnemonics` (2 languages), `test_windowgroup` +2, `tst_moduledock` +3, `tst_moduleheader` +2, `tst_marqueetext` +1, `tst_playeractions` +1 (menus by keyboard).


## ADR-0051 — Packaging: Windows installer + portable copy, Fedora RPM, Flatpak, a pinned vcpkg (11.3)
- **Date:** phase 11.3. **Status:** accepted. Linux packages built here (RPM built and its tests run; Flatpak built); the **Windows installer was never run on Windows by me** — the CI compiles it and tests install / start / uninstall on a runner, the by-hand pass is in `docs/QA.md` §7.
- **Windows installer: Inno Setup** (`packaging/windows/pulse.iss`, built by `windows-package.yml`; `choco install innosetup` if the runner lacks it). Chosen over WiX / MSIX / NSIS: a readable script, per-user install without administrator rights by default (`PrivilegesRequired=lowest` + the "all users" choice of `dialog`), `[Icons]` can carry an **AppUserModelID**, `[Registry]` handles `HKA` (HKCU or HKLM by install mode) with clean removal, French and English wizards, silent switches for the CI test. MSIX needs a signature to install at all, so it waits for a certificate. The installer takes the staged folder (`dist/Pulse`, the same one the portable zip is made of), does **not** remove the user's `%APPDATA%\PULSE` on uninstall (settings and library are the user's), and excludes `pulse.portable` so an installed copy can never turn portable.
- **File types on Windows** (the 10.4 leftover): a program id `PULSE.MediaFile` with the verbs `open` and `enqueue` (`--enqueue "%1"`), the program under `Applications\pulse.exe` (`SupportedTypes`), and **Capabilities + `RegisteredApplications`** so PULSE is offered in *Open with* and on the *Default apps* page. Windows 10/11 do not let a program make itself the default, so nothing is forced; one task, on by default, switches the whole registration. Every extension the player reads (`audioExtensions()` + `m3u m3u8 pls`) is registered in three places; **`test_installerscript` fails if the list drifts** from the player's (it reads the `.iss`).
- **AppUserModelID** (the 10.3 / 10.4 leftover): `platform::setAppUserModelId("org.pulseplayer.Pulse")` (`SetCurrentProcessExplicitAppUserModelID`, before the first window) and the installer's two shortcuts carry the same id (`test_installerscript` checks it equals `core::appId()`). The taskbar button, a pinned shortcut, the media flyout (SMTC) and the notifications are one application. The 10.3 worry (a pinned shortcut without an id losing its grouping) is gone for the installed copy; a **portable copy has no shortcut**, so a button the user pins from it gets the id from Windows when pinned while running.
- **The icon of `pulse.exe`** (Explorer, the taskbar, the shortcuts): `resources/windows/pulse.rc.in` → `pulse.rc` (CMake, `enable_language(RC)`), the ICO plus a VERSIONINFO (name, version from the project, licence). `make_icon.py` now draws **every size on purpose** (the line is thicker under 64 px): 16-512 px PNGs, a scalable SVG (the same drawing as text) and a 7-size ICO. This is the "to redraw before the package" of 10.1 / 10.4, as pixels; the design itself is unchanged.
- **Portable mode** (`core::portableDataDir`, `pulse.portable`): when that file sits next to the executable, `Settings`, the library, the cover and online caches and the user skins go to `<exe folder>/data` (`pulse.ini`, `library.db`, `covers/`, `online/`, `skins/`). A **marker file** rather than a command-line switch or a different binary: it survives file associations and a double click, the zip is the only difference between the two forms, and deleting the file undoes it. Qt-free (`GetModuleFileNameW` / `/proc/self/exe`), a pure function of a folder (`test_portablemode`), looked up once. Checked with the real binary (copied alone next to a marker, isolated XDG dirs: `data/pulse.ini`, `data/library.db` appear, nothing in the profile). The CI smoke test of the portable zip checks the same on Windows. **Not covered:** Qt's own caches (the QML disk cache and the GPU shader cache under `%LOCALAPPDATA%`) and the single-instance socket / pipe (keyed by the user, so a portable copy and an installed one hand each other their files); recent-files lists do not exist.
- **Linux: `cmake --install`** now installs the binary, the `.desktop` file, the icons (7 PNG sizes + SVG) and the **AppStream** `org.pulseplayer.Pulse.metainfo.xml` (`appstreamcli validate --no-net` passes; `test_desktopfile` checks it names the same id, desktop file and binary). Screenshots are missing (needs published URLs): to add for a store listing.
- **RPM: `pulse-player`** (a package called `pulse` would be read as PulseAudio; the program, the id and the `.desktop` stay `pulse` / `org.pulseplayer.Pulse`), `packaging/rpm/pulse-player.spec` + `build-rpm.sh` (a scratch `_topdir`, the last commit or `--worktree`; checks the spec's version equals CMake's). The build has **no network and no vcpkg**: Fedora's `-free` FFmpeg (decodes every supported format, ADR-0012), `taglib-devel` (≥ 2), `miniaudio-devel`, `kf6-kwindowsystem-devel` (blur), and the unit tests run in `%check` on Qt's offscreen platform (not the 50 000-track load test). Runtime: `qt6-qtdeclarative` (every QML module the interface imports) and `qt6-qtsvg` (the icon plugin) — the notes left by 3.1 and 3.x — plus recommended `qt6-qtwayland` and `xdg-desktop-portal`; `qsqlite` is part of `qt6-qtbase`. `Provides: bundled(...)` for what is in the executable (KISS FFT, Inter, JetBrains Mono, Lucide).
- **KISS FFT is vendored** (`third_party/kissfft/`, 131.2.0, BSD-3-Clause, unmodified, 7 files) and used **only when no installed one is found** (`find_package(kissfft CONFIG QUIET)` first, so vcpkg builds are unchanged): Fedora does not package it and a distribution build cannot download. Verified with a build without vcpkg and `test_spectrum`.
- **Flatpak: `org.pulseplayer.Pulse`** on the **KDE runtime 6.11** (Qt, QML, KF6 WindowSystem included; the QML modules and `qsvg` of the RPM's list are all in it). **FFmpeg is built in the manifest** (8.1.3, shared, LGPL: no programs, encoders, muxers, network or auto-detected libraries; only zlib) because the SDK has no FFmpeg headers, and the `ffmpeg-full` extension is the codec-rich build PULSE does not need (the ADR-0012 question, settled: not used). TagLib 2.3.2 and miniaudio 0.11.26 are modules too (sources by URL + sha256). Permissions: Wayland / X11 fallback, DRI, **PulseAudio socket**, the network (only the opt-in lookup uses it), **`xdg-music:ro`** (other folders through the file chooser portal), the notification and StatusNotifier names, and **`--own-name=org.mpris.MediaPlayer2.pulse`** (the name PULSE registers; the sandbox only allows `….<app id>` names by default).
- **Two sandbox problems found by reading the manifest rules, fixed in code (checked by tests, not on a real Flatpak run on the user's desktop):** (1) the **single-instance socket**: in a Flatpak only `$XDG_RUNTIME_DIR/app/$FLATPAK_ID` is shared between instances (the rest of the runtime folder and `/tmp` are private to each), so a second launch would never find the first; with `FLATPAK_ID` set the socket and the lock live there (`test_singleinstance`). (2) the **StatusNotifierItem name**: `org.kde.StatusNotifierItem-<pid>-<n>` is not a name a sandbox may own; with `FLATPAK_ID` set the item is `<app id>.StatusNotifierItem-<pid>-<n>` (always allowed; the watcher takes any service name; `test_statusnotifieritem`). Unchanged outside a sandbox.
- **vcpkg is pinned** (`builtin-baseline` in `vcpkg.json` = `43c5196…`, 2 Dec 2026): the versions the Windows build uses are the ones of the package the user validated (FFmpeg 9.1, TagLib 2.3.1, miniaudio 0.11.26). vcpkg reads its version files from its **own checkout**, which must therefore be at least as recent as the baseline (an older one fails with "no version database entry"), so both workflows now fetch vcpkg at the baseline commit (`git fetch --depth 1` + `bootstrap-vcpkg`) instead of using the runner's copy. Local effect: **a developer's vcpkg checkout older than the baseline must be updated once** (README). Checked here on a scratch checkout of that commit (Linux dependencies only: miniaudio, kissfft); **the Windows side (FFmpeg 9.1 from the baseline, the bootstrap on the runner) is checked by the next CI run only.**
- **Not done (and why):** **code signing** (a certificate costs money and is a release decision: SmartScreen warns, documented); **MSIX / winget / Chocolatey / Scoop** (need a signed, hosted release: 11.4 or later); **ARM64 Windows** (vcpkg `arm64-windows` + a Qt ARM64 kit + a runner: not available on the free plan); an **AppImage** (optional in the brief; the Flatpak and the RPM cover the targets); **a Flathub submission** (the id `org.pulseplayer.Pulse` is not tied to a domain the project owns — Flathub wants `io.github.<user>.Pulse` for a GitHub project, an id change touching the `.desktop`, MPRIS, the AUMID and the metainfo — and it wants screenshots and a tagged source); **a signed RPM repository / Copr**; the **updater** (the installer upgrades in place when run again; no in-app check, nothing to phone home); **removing the user's data on uninstall** (kept on purpose); a **screen-reader / Narrator pass** is still 11.2's.
- **Checks:** `test_portablemode` (5), `test_installerscript` (6), `test_singleinstance` +1, `test_statusnotifieritem` +1, `test_desktopfile` +1; the whole suite (79 tests) passes on a build with the pinned vcpkg; the **RPM built with its `%check`** (79 tests) and its binary started from the extracted package; the **Flatpak built**, the FFmpeg it builds (trimmed, 8.1.3) **passes `test_decoders` (80 cases, every format fixture)** when the test binary is pointed at its libraries, and **inside the sandbox** (`flatpak-builder --run`, private session bus) `FLATPAK_ID` and `$XDG_RUNTIME_DIR/app/<id>` are there and a second `pulse --enqueue` exits at once (forwarded to the first). Not run: the Flatpak on the user's real desktop (tray, MPRIS, sound).
