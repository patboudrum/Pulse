# PULSE — Architecture

> Living document, updated at the end of each phase. Current state: **phase 9.4** (Big Clock and Waveform Seeker; before it, 9.3: opt-in online lookup of lyrics and covers, 9.2: local lyrics, 9.1: covers).

## 1. Stack

| Area | Choice |
|---|---|
| Language / UI | C++20, Qt 6.8+ (Qt Quick / QML) |
| Build | CMake ≥ 3.24, CMakePresets, Ninja (CI) |
| Audio (step 2) | miniaudio via vcpkg (WASAPI / PipeWire-Pulse) — since 2.1; FFmpeg decoding (dynamic link) + TagLib tags — since 2.2; custom biquad EQ — since 4.1; KissFFT (via vcpkg) for the spectrum — since 2.5 |
| Tags | TagLib — tags and audio properties since 2.2 / 8.2; embedded pictures (`complexProperties("PICTURE")`, TagLib ≥ 2.0) since 9.1 |
| Lyrics (step 9.2) | TagLib reads USLT / SYLT and the generic `LYRICS` property; `.lrc` / `.txt` read with Qt Core (own text-encoding guess, cp1252 table); `LyricsController` reads on one pool thread, only while the module is shown |
| Waveform (step 9.4) | the player's own decoder (`openDecoder`, FFmpeg / miniaudio) at 8 kHz on one pool thread, only while the Waveform Seeker is shown; drawn by one scene-graph node (`WaveformView`) |
| Online lookup (step 9.3) | Qt Network (`QNetworkAccessManager`, only inside `pulse_online`, made at the first request): LRCLIB for lyrics, MusicBrainz + Cover Art Archive for covers; **off by default**, two switches in Options ▸ Online lookup; answers cached as small JSON files; tests use a web server on this machine |
| Covers (step 9) | `QImageReader` / `QImage` (Qt Gui) decode and scale; thumbnails cached as JPEG / PNG files + a small binary index in the user's cache directory; served to QML by an asynchronous `QQuickImageProvider` — since 9.1 |
| Database (step 8) | SQLite through Qt SQL (`QSQLITE`) — schema + migrations since 8.1; FTS5 full-text index since 8.4 (migration 2), duplicate index since 8.5 (migration 3) |
| OS integration (step 10) | KF6 KWindowSystem (KWin blur), DWM (Mica/Acrylic), QtDBus (our own StatusNotifierItem tray since 10.1, MPRIS2 since 10.2), WinRT (SMTC since 10.3) |
| Skins (planned, step 7) | Hybrid design tokens + assets (SVG/PNG/fonts), then optional JSON layout. **Skins never contain executable code.** |
| Tests | QtTest, run through CTest |
| Lint / format | clang-format (enforced in CI), clang-tidy (opt-in) |

## 2. Window strategy

- Default: **one docked window** containing internal modules (movable, snappable, shade-able) — works everywhere,
  including Wayland (clients cannot position their own windows there).
- Optional **detached windows** only on Windows and X11/XWayland (phase 6.4): the modules in windows of their own that stick to each other and move as groups.
- **Mini-player** (phase 6.3): the same window reduced to a strip, works everywhere.

## 3. Directory layout

```
CMakeLists.txt  CMakePresets.json  cmake/        build configuration and helpers
src/core/        Qt-free foundations (app info; later paths, logging)       [exists]
src/app/         main.cpp, application bootstrap, QML module "Pulse"        [exists]
src/audio/       engine, ring buffer, decoders (FFmpeg, miniaudio), (later: DSP EQ, FFT)  [exists: AudioEngine]
src/metadata/    tag + audio-property reader and embedded-picture reader (TagLib), Qt-free  [exists: TagReader, EmbeddedCover, EmbeddedLyrics]
src/playback/    playing order: next/previous, shuffle, repeat, Qt-free     [exists: PlayQueue]
src/playlist/    files/folders/playlist files → ordered list of audio files; M3U/M3U8/PLS read + write (Qt Core)  [exists: MediaFiles, PlaylistFile]
                 (the list itself is in PlayerController, its view in src/ui/PlaylistModel)
src/library/     SQLite database: schema, migrations, connection, folder scanner, queries, full-text search, play counter (Qt Core + Sql; tags via pulse_metadata); later covers, lyrics  [exists: LibrarySchema, LibraryDatabase, FolderScan, LibraryFolders, LibraryScanner, LibraryQuery, LibraryPlays, LibraryMissing, FolderWatcher; step 8, 9]
src/online/      online lookup (opt-in): requests + answers (OnlineLookup), disk cache (OnlineCache), the only network client (OnlineClient)  (Qt Core + Network)  [exists; step 9.3]
src/lyrics/      lyrics lookup and parsing: `.lrc` (synchronised) / tags (SYLT, USLT…) / `.txt` (Qt Core; tags via pulse_metadata)  [exists: Lyrics (findLyrics, parseLrc, parsePlain, decodeText); step 9.2]
src/cover/       cover lookup (tags, then cover.jpg / folder.jpg / front.png next to the file) + disk cache of thumbnails (Qt Core + Gui; tags via pulse_metadata)  [exists: CoverStore; step 9.1]
src/skins/       theme tokens, skin manifest, safe package reader (folder / .pulseskin zip), catalog + fallback  [exists: ThemeTokens, SkinLayout, SkinManifest, SkinPackage, ZipArchive, SkinLoader (SkinCatalog)]
src/settings/    preferences and persistence (QML module "Pulse.Settings")  [exists: Settings]
src/platform/    IWindowEffects + linux/ (KWin) + windows/ (DWM) + null     [exists, grows in step 10]
src/ui/          C++ view-models exposed to QML (module "Pulse.Ui")         [exists: WindowChrome, Theme, SkinManager, LanguageManager, PlayerController, PlaylistModel, PlaylistPersistence, LibraryController, LibraryModels, CoverImageProvider (+ `Covers`), LyricsController (+ `LyricsModel`), OnlineCoverController (`OnlineCover`), WaveformController (`Waveform`), WaveformView, DisplayFormat, Fonts]
qml/             QML components (flat): Main, TitleBar, PlayerModule, EqualizerModule, ModuleHeader, IconButton, ... [exists]
resources/       translations/ (pulse_fr.ts), icons/lucide/ (SVG), fonts/ (Inter, JetBrains Mono; OFL) [exists]
skins/           built-in skins (docs/skin-template = the model)            [exists: pulse-glass-dark, pulse-neon, pulse-light, pulse-retro]
tests/           unit/ and integration/
packaging/       windows/, rpm/, flatpak/, appimage/
docs/            this documentation set
.github/workflows/  CI
```

## 4. Module boundaries

- Each module is a CMake library `pulse_<name>` aliased as `pulse::<name>`. Libraries do **not** depend on the UI.
- `src/ui/` is the only layer that bridges the libraries to QML.
- Cross-module communication goes through C++ interfaces (e.g. `IAudioEngine`, `ILibrary`,
  `IPlatformIntegration`) and Qt signals on the UI side, so logic is testable without a window.
- Platform-specific code lives behind interfaces in `src/platform/`, with a no-op/fallback implementation.

### Glass window (phase 1.2)

```
Main.qml (Window, frameless, transparent)
 ├─ WindowChrome (Pulse.Ui)  ── IWindowEffects ──> KWinWindowEffects | DwmWindowEffects | Null
 ├─ GlassPanel   (rounded; tint = blurActive ? glassTint : solidTint)
 │   └─ TitleBar (drag → chrome.startMove, double-click → maximize, IconButton ×3)
 └─ ResizeHandles (8 grips → chrome.startResize(edges))
```

`WindowChrome` applies blur once the window is visible (native surface exists), and re-applies on
resize / maximize / "reduce transparency". `blurActive` drives the visual fallback.

### Player module and icons (phase 3.1, ADR-0016)

```
Main.qml ─ GlassPanel ─┬ TitleBar ── IconButton ×3 (minus / square|copy / x)
                       ├ PlayerModule ── display: DigitalClock · MarqueeText (title) · info line  · SpectrumView (3.4)
                       │                 seek zone (3.3) · controls row
                       │     controls: IconButton ×6 (prev, play, pause, stop, next, eject)  +  shuffle, repeat toggles
                       │     ⇄ PlayerController (state, hasMedia, hasNext, queueLength, shuffle, repeat)
                       └ temporary test bench (removed piece by piece by 3.2 - 3.5, 5.2; 3.5 took the language / output / transparency controls)
IconButton ── Icon ── Image "image://pulse-icons/<name>?color=<rrggbb>" ── IconProvider ── :/qt/qml/Pulse/Ui/icons/lucide/<name>.svg
```

- `PlayerModule` only *signals* `openRequested`; the file dialog stays in `Main.qml`. It holds no state of its own: everything
  shown comes from `PlayerController`.
- `Icon` re-requests the image when `color` changes (the provider caches by URL), so a themed colour hot-swap re-tints icons.

### Player display (phase 3.2, ADR-0017)

```
PlayerController.position / duration ─┐
Settings.showRemainingTime ("display/showRemainingTime") ─┴─> DigitalClock ── DisplayFormat.clock()  (Pulse.Ui, pure, tested)
PlayerController.artist / title ──────> PlayerModule.titleText ──> MarqueeText (scrolls only if wider than its box)
PlayerController.bitrate / sampleRate / channels ──> PlayerModule.infoText  (DisplayFormat.kilohertz() + qsTr words)
main ── registerBundledFonts() ──> QFontDatabase ◀── Theme.fontFamily / fontFamilyDigital ("Inter", "JetBrains Mono")
```

- Numbers are formatted in C++ (`DisplayFormat`, unit-tested), words in QML (`qsTr`), so a language switch re-translates them.
- `MarqueeText` animates only while `running` (player is *playing*) **and** the window is visible and not minimised: no animation
  frame is requested while paused, stopped or minimised. Pausing keeps the scroll position; a new track or a resize restarts it.
- The font files are Qt resources of `pulse_ui` (`:/qt/qml/Pulse/Ui/fonts/<family>/<file>.ttf`), registered once at start-up.

### Sliders (phase 3.3, ADR-0018)

```
PlayerModule:  display · seekZone ─ PulseSlider ── committed ──> PlayerController.seek(s)
                                           ▲ value = position     (clock previews dragValue while held)
               levels ─ PulseSlider (volume)  ── moved ──> PlayerController.volume  (knob 0..1) ─ gainForVolume = knob² ─> AudioEngine
                      └ PulseSlider (balance) ── moved ──> PlayerController.balance (-1..1)  ─────────────────────────────> AudioEngine
               controls (transport · shuffle · repeat)
main ── restore ──> Settings.volume / balance ◀── volumeChanged / balanceChanged ── PlayerController   (file written 400 ms after the last change)
```

- `PulseSlider` holds no state: the parent binds `value` and acts on `moved` / `committed`, so the sliders always show the real engine
  state (e.g. a seek made elsewhere, a restored volume).
- QML interaction tests: `tests/qml` (qmltestrunner, stub `Pulse.Ui` module).

### Menus, shortcuts and actions (phase 3.5, ADR-0020)

```
Main.qml ─ PlayerActions (invisible Item: PulseAction × 21, bare-key ones disabled while `suspended`)
 │            ├ signals: open / add / quit / minimize / toggleMaximize / shortcuts / about  ──> answered by Main.qml
 │            └ state: PlayerController · Settings · LanguageManager (what a command does)
 ├ TitleBar
 ├ PlayerMenuBar (MenuBar: File · Play · Options · View · Help; PulseMenu / PulseMenuItem / PulseMenuSeparator)
 │      `menuOpen` ──> PlayerActions.suspended        Options ▸ Language · Audio output (Instantiator, refreshed on open)
 ├ PlayerModule ── IconButton.shortcutText (from the actions) ──> PulseToolTip "Play (X)"
 └ ShortcutsDialog (built from the actions) · AboutDialog   (PulseDialog: modal, themed, scrolling)
PulseSlider: Keys.onShortcutOverride keeps ← → ↑ ↓ PgUp PgDn Home End while focused
```

- Everything is Qt Quick Controls **Basic**, themed by `Theme` tokens; the menus are in-window popups. Language and audio output moved here
  from the test bench (the bottom diagnostics block was removed in 8.4: the error line moved to the player display, the spectrum tuning to Options ▸ Spectrum).
- `PlayerController.muted` (not persisted) silences the engine without moving the volume knob.

### Spectrum display (phase 3.4, ADR-0019)

```
AudioEngine ─ tap ─> SpectrumService (analysis thread) ─> SpectrumProvider (`Spectrum`, ~60 Hz timer, only while enabled & playing)
                                                              │ frameChanged
Settings.visualization (0 bars · 1 scope · 2 off) ──> SpectrumView.mode      ▼
Theme.spectrumStart / spectrumEnd ────────────────> SpectrumView ── source: Spectrum   (reads bands / waveform when painting)
                                                      │ SpectrumGeometry: buildBars / buildScope / PeakHold (pure, tested)
                                                      ▼
                                      one QSGGeometryNode + QSGVertexColorMaterial (vertex colours = the gradient)
PlayerModule: Binding Spectrum.enabled = window visible & not minimised & mode ≠ off;  click / Enter on the area = next mode
```

### Design tokens and theme (phase 1.3)

```
skins/pulse-glass-dark/skin.json ──embedded──> :/qt/qml/Pulse/Ui/skins/pulse-glass-dark/skin.json
        │ parseTheme()  (pulse::skins, Qt-only, strict validation, missing key → default)
        ▼
ThemeTokens (struct; member initialisers = Glass Dark, last-resort fallback)
        ▼
Theme (Pulse.Ui QML singleton, one property per token, all notified by `tokensChanged`)
        ▼
QML: `import Pulse.Ui` → `color: Theme.text`, `radius: Theme.cornerRadius`, `font.family: Theme.fontFamily`
```

- Token groups: `colors`, `metrics`, `fonts`. Colours are `#RGB` / `#RRGGBB` / `#RRGGBBAA` (CSS order).
- `Theme::applyTokens()` is the hot-swap entry point (called by `SkinManager`, see below); `applyJson()` validates a
  document first and an invalid one is rejected, the current theme being kept.
- QML files never contain colour/size/font literals for themeable things; they read `Theme`.

### Skins: catalog, selector, hot swap, player layout (phases 7.1 – 7.4)

```
embedded :/…/skins/<id>/  +  ~/.local/share/pulse/skins/<id>/ or <id>.pulseskin     (%APPDATA%\PULSE\skins on Windows)
        │ SkinCatalog.rescan()  (manifests only: name, author, tokens, hasPreview, or the error)
        ▼
SkinManager (QML singleton, app-owned)  ── skins / activeSkin / failedSkin / failedReason ──> SkinsDialog (View ▸ Skins…)
        │ apply(id): load() whole skin → register fonts → setSkinIcons() → Theme.applyTokens(tokens, name, layout) → release old fonts
        │ start(Settings.skin) at launch: resolve() = the skin or the built-in default (preference untouched)
        └ skinChosen(id) ──> Settings.skin            SkinPreviewProvider: image://pulse-skin-preview/<id>
```

- A switch is atomic: a skin that cannot be read or whose font Qt refuses changes nothing and reports why.
- **Player layout (7.4, ADR-0034):** the manifest's optional `layout.player` (`PlayerLayout`: `zones`, `clock`, `displayHeight`, `volumeBalance`, `buttons`, `margin`) is validated like the tokens
  and reaches QML as `Theme.player…`. `PlayerModule` places its four rows from it (`zoneY()`); `Main.qml` makes the window as much taller / shorter as the player (`player.layoutExtra`).
  Only the player module is arranged by a skin: the module stack, the window limits and the mini-player are not.
- `Theme` is created in `main` (not default-constructible, so that QML gets that very instance); `Icon.qml` reloads its image
  on `Theme.skinRevision`, so a skin's icons replace the built-in ones live.

### Library database (phase 8.1, ADR-0035)

```
LibrarySchema   libraryMigrations()  v1 = folders · tracks · play_history (+ indexes)      (data only; never edit a shipped step)
LibraryDatabase open(path):  driver? → mkdir → open → read user_version (header check; damaged → <path>.bad + new file)
                             → PRAGMA foreign_keys=ON, journal_mode=WAL, synchronous=NORMAL
                             → applyMigrations(): per step  BEGIN IMMEDIATE → re-read user_version → statements → user_version=N → COMMIT
```

- **One `LibraryDatabase` (= one connection) per thread** on the same file: the scanner (8.2) writes, the UI reads (WAL).
- `tracks` is denormalised on purpose (artist / album are text columns, `COLLATE NOCASE`; unknown = `''` / `0`, never-played = `NULL`); the Artist → Album tree is a `GROUP BY` served by an index.
  `play_history` holds each play; `tracks.play_count` / `last_played_at` are the totals the "most played" / "recent" views sort by.
- A database from a newer PULSE is refused untouched (`DatabaseError::NewerSchema`); a failed step is rolled back (`MigrationFailed`).

### Library scanner (phase 8.2, ADR-0036)

```
UI thread                                 scanner thread (low priority, own LibraryDatabase connection)
LibraryScanner ── addFolder/removeFolder ─▶ Worker::run(job, epoch)
  (QObject, public API, signals)            ├─ addWatchedFolder()  overlap rules, one BEGIN IMMEDIATE transaction
  cancel() = ++epoch (atomic)               └─ scanFolder(db, id, root, cancelled, progress)
  ◀── started · progress · folderScanned · folderAdded · folderRemoved · libraryChanged · finished · unavailable
scanFolder: load known rows of the folder → walk the tree (files, then sub-folders; each real folder once) →
            size+mtime equal: skip · else readMetadata + upsert (ON CONFLICT(path)), 200 rows per transaction →
            rows not seen: missing=1 (only if the scan ran to the end) · folders.last_scan_at
```

- `FolderScan` (synchronous, no threads) and `LibraryFolders` are plain functions on a `QSqlDatabase`, tested without a thread; `LibraryScanner` only adds the thread, the queue and the signals.
- Requests run in order; `cancel()` stops the running scan and voids the queued ones (not a `removeFolder`, not requests made afterwards). The destructor cancels, waits and closes the connection in the worker thread.

### Library module (phase 8.3, ADR-0037)

```
main.cpp:  LibraryController library(player, LibraryDatabase::defaultPath())   (after the player it plays through) ; library.start() once the QML is loaded
                                    │ owns                                  │ owns
                         LibraryScanner (8.2, own thread)        LibraryDatabase (UI connection: reads only)
folder dialog ─ Library.addFolder(url) ─▶ scanner.addFolder ─▶ folderAdded ─▶ folderNotice(kind, path, merged) ─▶ LibraryModule status line
scanner.libraryChanged ─▶ (500 ms coalescing timer) ─▶ reloadAll() ─▶ queryFolders / queryArtists / queryAlbums / queryTracks (LibraryQuery)
                                                                         ─▶ LibraryEntryModel ×3 (sources · artists · albums) · LibraryTrackModel
LibraryModule  sources ─▶ artists ─▶ albums ─▶ tracks      selectSource / selectArtist / selectAlbum (row, 0 = "all"); each narrows what is below
               Play / double-click / Enter ─▶ Library.playSelected() ─▶ PlayerController.openMedia(urls)    (replaces the playlist, starts it)
               Add to playlist            ─▶ Library.addSelected()  ─▶ PlayerController.addMedia(urls)
Settings.libraryVisible / libraryShaded / moduleOrder ("library" third; "albumart" fourth since 9.1) ─▶ Main.qml (stack height, DetachedWindow "library") · PlayerModule ML button · View ▸ Library / Alt+L
```

- `LibraryQuery` is plain functions on a `QSqlDatabase` (Qt Core + Sql), unit-tested on an in-memory database. Tracks flagged `missing` are never listed. The *artist* of a track is its album artist when the tags give one, else its artist (so a
  compilation is one entry); names are grouped case-insensitively by SQL and **sorted with `QCollator`** (ranks computed on the distinct names, then integer sorts: 20 000 tracks in ~50 ms).
- `LibraryEntryModel` (read-only rows with a `kind` of "all" / "unknown" / "item": the module words the first two) serves the three small lists; `LibraryTrackModel` serves the table, with the playlist's click / Ctrl / Shift selection,
  kept across reloads by track id. `LibraryController` keeps the choices as *names* and ids (not rows), so a reload that moves rows keeps the choice, and a choice that no longer exists falls back to "all".
- `LibraryModule.qml` owns no state but the table cursor; `LibraryPane.qml` is one of the small lists. The folder dialog belongs to `Main.qml` (the module only asks), like the playlist's file dialogs.

### Library search, smart views, play counter (phase 8.4, ADR-0038)

```
LibrarySchema v2:  tracks_fts = FTS5, contentless, unicode61 remove_diacritics 2, prefix 2/3   (title artist album album_artist genre name)
                   triggers on tracks: AFTER INSERT / AFTER DELETE (also by ON DELETE CASCADE) / AFTER UPDATE OF tags+path  keep it in step; the scanner knows nothing of it
LibraryModule  search box ─▶ Library.searchText ─(150 ms after the last key)─▶ applySearch() ─▶ filter.search = "que bohe"
               LibraryFilter { folderId, view, search, artist, album } ─▶ buildWhere(): missing = 0 · folder · view (top-N subquery) · artist · album · id IN (… tracks_fts MATCH '"que"* "bohe"*')
               sources list = All music · folders · Recently added · Most played · Never played · History   (entries of kind "view", key recent|most|never|history)
               table gets a `stat` role: added date / play count / last-played date  (Library.statKind says which; the module adds the column)
PlayerController.mediaChanged / stateChanged ─▶ LibraryController ─▶ PlayTracker (listening time, threshold) ─▶ recordPlay(): UPDATE tracks + INSERT play_history in one transaction
                                                                  ─▶ playRecorded(path) ─▶ reload the view if it follows plays, else only the counts of the views
```

- `searchExpression()` turns what the user types into the `MATCH` text: every word a quoted prefix term, all required; punctuation separates words and nothing typed reaches FTS5 as syntax. Accents and case are folded by the tokenizer.
- The search narrows **all three lists and the table**, inside the chosen source or view; the view's top-N is taken first, so "search inside History" means inside the 200.
- `PlayTracker` is pure logic (fed by `LibraryController` with the time elapsed while the player is playing), so its rule is unit-tested without a clock.

### Following the folders, missing files, duplicates (phase 8.5, ADR-0039)

```
scan of folder F ─▶ ScanSummary { …, adopted, directories[] }  ─▶ LibraryController ─▶ FolderWatcher.setDirectories(F, dirs)   (QFileSystemWatcher, UI thread)
file created / deleted / moved in a watched directory ─▶ directoryChanged ─▶ folder F dirty ─(quiet 2 s, or 30 s at most)─▶ folderChanged(F) ─▶ scanner.rescanFolder(F) ─▶ (loop: new directories watched)
Options ▸ Watch library folders ─▶ Settings.libraryWatch ─▶ main ─▶ Library.setWatching()   (on: rescanAll)
end of a scan that added or lost files ─▶ adoptMovedFiles(): missing row + unambiguous never-played live row (size, length, title, artist, album) ─▶ history moves to the live row, missing row deleted
sources list += Duplicates (always) · Missing files (only when something is missing)       entries of kind "view", key duplicates | missing; statKind "path" ─▶ Location column, no Album column
Missing: Forget ─▶ Library.forgetSelected() ─▶ scanner.forgetMissing(paths) ─▶ forgetMissingTracks (WHERE missing = 1) ─▶ missingForgotten(n) ─▶ notice ; the entry leaves the list when nothing is missing
LibrarySchema v3: idx_tracks_title_artist  ─▶ duplicateIdsSql(): t.id WHERE EXISTS (twin: same title+artist, |Δduration| ≤ 2 s, not missing)
```

- `FolderWatcher` is a plain `QObject` of `pulse_library` (Qt Core), tested with real files; it never scans, it only says *which* folder to scan. `LibraryScanner` gained one request, `forgetMissing`, which (like a removal) `cancel()` leaves alone.
- `LibraryView` gained `Duplicates` and `Missing`; `Missing` is the only view whose base condition is `missing = 1`. `ViewStat::Path` makes the table's extra column show the `path` role.

### Covers (phase 9.1, ADR-0040)

```
audio file ─▶ CoverStore.thumbnailFile(path)  (thread-safe; work done outside the lock)
   1. index hit? (path → size + mtime unchanged)  ─▶ thumbnail name, or "no picture of its own"
   2. else pulse_metadata::readEmbeddedCover()  (TagLib "PICTURE": Front Cover, else the first)  ─▶ decode ─▶ thumbnail
   3. else the folder: cover | folder | front | album | albumart  ×  jpg | jpeg | png | webp | bmp  (any case)  ─▶ decode ─▶ thumbnail
        folder answers are cached per directory (directory mtime + the image's size / mtime)
thumbnail = ≤ 320 px, never enlarged, "<cache>/<sha-256 of the source bytes, 40 hex>.jpg|png"  (an album's tracks share one file)
<cache> = ~/.cache/pulse/covers   (%LOCALAPPDATA%\cache\PULSE\covers)     index.bin = QDataStream, versioned, written ≤ every 10 s and at exit
main: CoverStore (before the engine) ─▶ CoverImageProvider (engine-owned, own 2-thread pool) ─▶ image://pulse-cover/<base64url(path)>
      housekeeping pool: CoverStore.trim(256 MB) once at start (oldest thumbnails first)
QML:  Covers.url(path) ─▶ CoverImage { path } ─▶ Image (async)   hasCover = Ready && implicitWidth > 1   (no cover = a 1 × 1 transparent answer)
      AlbumArtModule (`side` or horizontal) ─ PlayerController.source / title / artist / album      PlaylistModule rows · LibraryModule track rows ─ 18 px CoverImage
Settings.albumArtVisible / albumArtShaded ─▶ Main.qml: stacked = a 220 px panel RIGHT of the stack (`sideWidth`; the stack items get `rightMargin: sideWidth`; window wider by it; taller only by `sideExtra` = what the column — album art + lyrics, ADR-0042 — lacks of the stack's height; 280 px wide while the lyrics are shown) · detached = DetachedWindow "albumart" · PlayerModule button · View ▸ Album art / Alt+A
```

- `CoverStore` is not a `QObject` and knows nothing of QML: it serves MPRIS / SMTC (10.2, 10.3) with `thumbnailFile()` (a real file path). The image provider is the only Quick-aware piece.
- Nothing is read until a view asks: the scanner does not look at covers (50 000 tracks would mean 50 000 tag reads at scan time); a row that is drawn asks, off the UI thread.
- Everything that comes from outside is checked: embedded pictures and image files ≤ 24 MB, ≤ 40 megapixels, aspect ≤ 10:1, ≥ 8 px a side; the index is validated on load (magic, version, counts, and every thumbnail name must be exactly 40 hex digits + `.jpg` / `.png`, so a doctored index cannot name a path).


### Lyrics (phase 9.2, ADR-0041)
```
audio file ─▶ pulse::lyrics::findLyrics(path)   (blocking: files; never throws)
   1. <name>.lrc with time stamps                 ─▶ synced   (Source::LrcFile)
   2. tags: ID3v2 SYLT in ms (mp3/flac/wav/aiff)  ─▶ synced   (TagSynced)      pulse_metadata::readEmbeddedLyrics (TagLib, Qt-free)
   3. tags: text field that is LRC text           ─▶ synced   (TagText)
   4. <name>.lrc without stamps                   ─▶ plain    (LrcFile)
   5. <name>.txt                                  ─▶ plain    (TextFile)
   6. tags: USLT / LYRICS / UNSYNCEDLYRICS / ©lyr ─▶ plain    (TagText)
   text files: regular files only, ≤ 1 MiB, BOM → strict UTF-8 → cp1252; ≤ 5 000 lines of ≤ 2 000 chars
main: LyricsController(player) ─ PlayerController.mediaChanged ─▶ (only while `enabled`) 1-thread QThreadPool ─▶ queued adopt(generation, path, lyrics)
      PlayerController.positionChanged ─▶ activeLine = Lyrics::lineAt(ms)  (upper_bound; signal only on change)
QML:  LyricsModule ─ Binding { Lyrics.enabled = visible && !shaded } · ListView(Lyrics.model: text, timeMs) ApplyRange centred on activeLine · TapHandler ─▶ Lyrics.seekToLine(row)
Settings.lyricsVisible / lyricsShaded ─▶ Main.qml: stacked = the side column under the album art (ADR-0042: `side`, height = `parent.height - y`, ≥ `minListHeight`; `sideExtra`; column top = the player's display top) · detached = DetachedWindow "lyrics" · PlayerModule button · View ▸ Lyrics / Alt+Y
```
- `pulse_lyrics` is plain functions on strings and files (no QObject, no QML): MPRIS (10.2) could publish the text from it. The controller is the only Quick-aware piece.
- Nothing is read until the module is open: a hidden module costs no tag read per track. Answers are generation-stamped; the controller waits for its pool in its destructor.

### Online lookup of lyrics and covers (phase 9.3, ADR-0043)
```
Settings.onlineLyrics / onlineCovers  (off by default; written only by OnlineConsentDialog's "Turn on", or off from the menu)
   ─▶ main.cpp ─▶ LyricsController::setOnlineEnabled · OnlineCoverController::setOnlineEnabled
        both also need: a view looking (module shown, not rolled up) and a service (OnlineClient*, OnlineCache*) -- `onlineWanted()`

lyrics  LyricsController::lookUp  (pool thread: findLyrics = the 6 local steps; none + online + canSearchLyrics ─▶ OnlineCache::lyrics)
          Found(cache) ─▶ lyrics (Source::Online)   NotFound(cache, <7 d) ─▶ onlineState "notfound"   Miss ─▶ state "searching", timer 800 ms
          timer ─▶ OnlineClient::fetchLyrics ─▶ GET lrclib /api/search?track_name&artist_name ─▶ parseLyricsSearch (same title+artist, ±3 s, synced first)
          lyricsReady ─▶ OnlineCache::storeLyrics (Ok / NotFound only) ─▶ model.setLines · onlineState "" / "notfound" / "failed"
cover   OnlineCoverController::lookUp  (pool thread: CoverStore::thumbnailFile = own cover? ─▶ nothing; else OnlineCache::cover + file still there?)
          Miss ─▶ "searching", timer ─▶ OnlineClient::fetchCover ─▶ [1.1 s slot] GET musicbrainz /ws/2/release/?query=release:"…" AND artist:"…"
          ─▶ parseReleaseSearch (score ≥ 80, same title; ≤ 3) ─▶ GET coverartarchive /release/<uuid>/front-500 (─▶ 307 ─▶ archive.org picture; 404 ─▶ next release)
          coverReady ─▶ pool: CoverStore::addPicture (decode + thumbnail) ─▶ OnlineCache::storeCover ─▶ OnlineCover.url = file:<thumbnail>
QML:  LyricsModule (states + footer "online (LRCLIB)") · AlbumArtModule ─ Binding { OnlineCover.enabled = visible && !shaded } · CoverImage { fallback: OnlineCover.url }
      PlayerMenuBar Options ▸ Online lookup ─ onlineConsentRequested(kind) ─▶ Main.qml ─▶ OnlineConsentDialog.ask(kind)
```
- `OnlineClient` is the only place that talks to the network. It has no policy: callers check the user's switch. One `QNetworkAccessManager`, created at the first request. Per request: 15 s transfer timeout, a size limit enforced while the body arrives (abort), redirects `NoLessSafe` ≤ 5, no cookies, no cache, `User-Agent` + `Accept-Language: *` only. MusicBrainz requests are spaced by a slot counter (1.1 s). `cancel(id)` aborts the reply and the signal never comes; the destructor aborts everything silently.
- The controllers are generation-stamped like `LyricsController` of 9.2; both cancel the request on track change, module hidden and switch off, and their destructors cancel before the pool is waited for. `main.cpp` declares the client and the cache **before** the controllers (the controllers talk to them while being destroyed).
- Testability: the base URLs of the three services are `Endpoints` (constructor argument, defaults are the real https URLs); the tests point them at `tests/unit/FakeHttpServer.h`. Nothing in the tests, and nothing in a normal run, reaches the Internet unless a user turns a switch on.

### Big Clock and Waveform Seeker (phase 9.4, ADR-0044)
```
audio file ─▶ pulse::audio::analyzeWaveform(path, ≤2000, cancel)   (blocking: decodes the whole file at 8 kHz; never throws; nullopt = failed / >4 h / cancelled)
                  openDecoder ─▶ peak of each 256-frame block ─▶ reduceToPeaks (≤ 2000 slices, max of each, normalised)  (cut on the frames really decoded)
main: WaveformController(player) ─ PlayerController.mediaChanged ─▶ (only while `enabled`) memory cache hit (8, by path) ─▶ ready
                                                                   or 1-thread QThreadPool ─▶ queued adopt(generation, path, peaks) ─▶ ready / failed
      state: idle ─ analysing ─ ready / failed ; hiding the view while analysing ─▶ clear() (flag set, generation bumped)
QML:  WaveformModule ─ Binding { Waveform.enabled = visible && !shaded }
        baseView  WaveformView { peaks: Waveform.peaks, muted }  +  Item { clip, width = fraction × W } { WaveformView { accent } }   (nothing repaints while playing)
        MouseArea: press/move ─▶ scrubFraction ; release ─▶ PlayerController.seek(fraction × duration)
      BigClockModule ─ Text { DisplayFormat.clock(position, duration, Settings.showRemainingTime) } · click ─▶ toggles Settings.showRemainingTime (the player's counter too)
Settings.bigClockVisible / bigClockShaded / waveformVisible / waveformShaded ─▶ Main.qml: stacked = ModuleDock "bigclock" / "waveform" (full width, `heights`, `stackExtra`)
      · detached = DetachedWindow "bigclock" / "waveform" (fixed height) · View ▸ Big clock (Alt+B) / Waveform (Alt+W) · no player button
```
- `analyzeWaveform` is in `pulse_audio` (Qt-free) next to the decoders; `reduceToPeaks` is exported for the tests. The view's layout is a pure function (`layoutWaveformBars`), tested without a window; the on-screen test skips itself offscreen (no GPU), like the spectrum view's.
- The picture is peaks, normalised: a quiet track is as tall as a loud one. Nothing is written to disk; the key of the memory cache is the path (`reload()` forgets it).

### Notification-area icon (phase 10.1, ADR-0045)
```
Linux:   platform::StatusNotifierItem (Qt D-Bus only)  ─ org.kde.StatusNotifierItem  @ /StatusNotifierItem   (identity, tooltip, IconPixmap ×6, Activate / SecondaryActivate)
                                                       ─ com.canonical.dbusmenu       @ /MenuBar              (GetLayout … Event; LayoutUpdated)
                                                       ─ watches org.kde.StatusNotifierWatcher (+ IsStatusNotifierHostRegistered): available() ; registers when available && shown ; again if the watcher returns
         ui::SystemTray (QML element: visible, tooltip, iconSource, items [{id, text, enabled, visible, separator}], available ; activated / middleClicked / itemTriggered(id))
Windows: qml/TrayBackendWindows.qml (Qt Labs Platform SystemTrayIcon, loaded by a Loader only there) — the same properties
QML:     TrayIcon.qml  (the menu, the tooltip, what a click does)  ─ Binding { Tray.available = backend.available }
         Main.qml      visible: !Tray.windowHidden ; onClosing: if (!quitting && Tray.closeRequested()) refuse ; Connections { Tray.showRequested → raise / activate ; Tray.quitRequested → quitting = true; Qt.quit() }
C++:     ui::TrayController  (QML singleton `Tray`)   iconWanted ← Settings.trayIcon · closeToTray ← Settings.closeToTray · available ← the backend
           iconShown = iconWanted && available · hideOnClose = iconShown && closeToTray && !sessionEnding · windowHidden (only while iconShown)
           icon gone ⇒ window shown again · quitOnLastWindowClosed off while hidden / hiding · commitDataRequest ⇒ a close is a close
```
- Why the icon is not Qt's: see ADR-0045 (the forced `xdgdesktopportal` platform theme makes no tray icon; the KDE theme's one needs `QApplication`). `StatusNotifierItem` is Qt-only (no KDE library) and knows nothing of QML; `SystemTray` is its only QML-facing user.
- A module window that was hidden with the main one is hidden through its `shown` binding (`!Tray.windowHidden`): it goes through the same `onVisibleChanged` as hiding the module, and comes back where it was.
- 10.2 (MPRIS2) will use the same Qt D-Bus; `TrayController` is the model for "a feature whose absence must never trap the user" (`available` is told by the backend, never assumed).

### Media controls of the desktop (phase 10.2, ADR-0046)
```
platform::MediaSession  (every platform; abstract QObject)
   push:    setState(MediaSessionState{ hasTrack, track{id, title, artists, album, albumArtists, genres, artFile, url, lengthUs, trackNumber, discNumber},
                                        playback, repeat, shuffle, volume, canPlay / canPause / canGoNext / canGoPrevious / canSeek })  ·  setPosition(µs)  ·  announceSeek(µs)
   request: signals play / pause / playPause / stop / next / previous / seekRequested(offset µs) / positionRequested(trackId, µs) / volume / repeat / shuffle / openRequested(url) / raise / quit
Linux:   platform::MprisService : MediaSession  (Qt D-Bus only)   org.mpris.MediaPlayer2[.pulse | .pulse.instance<pid>]  @ /org/mpris/MediaPlayer2
            adaptors  org.mpris.MediaPlayer2 (root)  +  org.mpris.MediaPlayer2.Player     PropertiesChanged = only what differs (never Position) · Seeked
Windows: platform::SmtcSession : MediaSession  (every platform, tested; ADR-0047)      main.cpp: WinrtSmtcBackend + SmtcSession + the same MediaSessionController ; backend.attach(main window)
            SmtcSession ─ setDisplay(SmtcDisplay{ Closed / Stopped / Playing / Paused, can*, title, artist, album, albumArtist, genres, trackNumber, artUrl, repeat, shuffle }) ─▶ SmtcBackend
                        ─ setTimeline(SmtcTimeline{ length, position, canSeek })  only on a change / a seek / a drift > 2 s from Windows' own extrapolation
                        ◀─ buttonPressed(Play / Pause / Stop / Next / Previous) · positionRequested(µs) · repeatRequested · shuffleRequested
            SmtcBackend (abstract)  ◀─ WinrtSmtcBackend (Qt, Windows: window handle, re-posts Windows' thread to the GUI thread)  ─▶ winsmtc::Controls (WinrtSmtc.cpp, C++/WinRT, no Qt)
C++:     ui::MediaSessionController(player, session, coverStore)     setOnlineCache(cache) · setOnlineEnabled(bool) · refreshArt()
            PlayerController  stateChanged / queueChanged / mediaChanged / shuffle / repeat / volume ─▶ one publish per event-loop turn ─▶ session.setState
                              positionChanged ─▶ session.setPosition        seeked(s) ─▶ session.announceSeek
            session requests ─▶ PlayerController.play / pause / togglePlayPause / stop / next / previous / seek / setVolume / setShuffle / setRepeat / openMedia(url, audioOnly)
            cover:  1-thread pool ─ CoverStore.thumbnailFile(path)  ─ none & online covers allowed ─▶ OnlineCache.cover(query) (read only) ─▶ pathOfThumbnail ─▶ queued adoptArt(generation)
main.cpp (Linux):  MprisService + MediaSessionController after the player, covers and cache ; raiseRequested ─▶ Tray.showWindow ; quitRequested ─▶ Tray.quit ; OnlineCover.changed ─▶ refreshArt
```
- The controller is the only code that knows both sides, and it is not Linux-specific: the rules (a seek past the end is "next", a position is only taken for the loaded track, `OpenUri` is a local audio file) are tested once on a fake session. `MprisService` knows nothing of the player and is tested on a private session bus.
- Track ids are a counter (`/org/pulse/Track/<n>`), new each time the loaded file changes; clients hand it back in `SetPosition`, which is how a stale position is refused.
- No bus, no service: `active()` is false, every call is a no-op and the player is unaffected (same stance as the tray: a feature whose absence is not an error).

### Instance unique, lancement, notifications (phase 10.4, ADR-0048)
```
main.cpp:  parser(files…, --enqueue/-e, --new-instance)  ─▶  LaunchRequest{ arguments, directory = cwd, enqueue }
           platform::SingleInstance(name, lockFile).acquire(request)      (before settings / player / window; QLockFile around connect-or-listen)
              ├─ Forwarded    another PULSE took it ({"v":1,…}\n ─▶ "ok\n")  ─▶ return 0
              ├─ Primary      QLocalServer listening ─▶ launchRequested(LaunchRequest)  (validated: version, types, ≤ 4 MiB, ≤ 100 000 args, 5 s)
              └─ Unreachable  could not tell (no lock / socket, instance silent)  ─▶ run on its own
ui::LaunchHandler(player)   handle(request):  urlsFromArguments(args, directory) ─▶ enqueue ? addMedia : openMedia ;  showRequested() unless (enqueue && files)
                            this launch's own request ─▶ handle ;  later ones ─▶ SingleInstance.launchRequested ─▶ handle ;  showRequested ─▶ Tray.showWindow

MediaSessionController.published(state) ─▶ ui::TrackNotifier.onState        (QML singleton `TrackNotifier`; Settings.trackNotifications ─▶ enabled)
   new track id + Playing + enabled + application not active ─▶ 300 ms ─▶ notificationRequested(title, "Artist\nAlbum", artFile)
      Linux:   ─▶ platform::DesktopNotifier.notify ─▶ org.freedesktop.Notifications  GetCapabilities (once) · Notify(replaces_id = the last one, hints: image-path, desktop-entry, urgency 0)
      Windows: ─▶ TrayIcon.qml.notify ─▶ TrayBackendWindows.notify ─▶ SystemTrayIcon.showMessage
resources/linux/org.pulseplayer.Pulse.desktop  (Exec=pulse %U · MimeType · Action Enqueue: pulse --enqueue %U)  +  icon  — installed by `cmake --install`; desktopFileName = appId = MPRIS DesktopEntry
```
- The media keys are not handled here: they arrive as MPRIS / SMTC requests (above). A second route would fire twice on desktops that do both.
- Everything the program must be able to do without is optional in the same way as the tray and MPRIS: no lock / socket ⇒ two windows, no bus / server ⇒ no notification.

### Internationalisation (phase 1.3)

- Source language is **English** (`qsTr("...")`); French is `resources/translations/pulse_fr.ts`, compiled by
  `qt_add_translations` into `:/i18n/pulse_fr.qm`. Refresh the `.ts` with
  `cmake --build build/debug --target update_translations`.
- `LanguageManager` (created in `main`, exposed to QML as a singleton) resolves `system | en | fr`,
  installs the `QTranslator` and calls `QQmlEngine::retranslate()` → live language switch.

### Preferences (phase 1.4)

```
$XDG_CONFIG_HOME/PULSE/pulse.ini  (Linux)  ·  %APPDATA%\PULSE\pulse.ini  (Windows)
        │ QSettings (INI), validated on read, written immediately on every change
        ▼
pulse::settings::Settings  (QObject, QML singleton `Settings` — `import Pulse.Settings`)
   language · reduceTransparency · skin      (typed properties + NOTIFY signals)
        ▲                         │
 main.cpp: LanguageManager        QML: WindowChrome { reduceTransparency: Settings.reduceTransparency }
 ⇄ Settings.language              (the toggle writes Settings.reduceTransparency)
```

- Keys: `interface/language`, `appearance/reduceTransparency`, `appearance/skin`, `schemaVersion` (root).
  Avoid a section named `general`: QSettings treats it as the root group.
- Validation is on *shape* only (language tag, skin id = `[A-Za-z0-9][A-Za-z0-9._-]{0,63}`, never a path);
  the module that uses a value decides whether it exists. Invalid / missing → default, with a warning.
- Libraries do not read the file: `main` / QML hand values to them. New preferences are added as a typed
  property + key in `Settings` (+ a test); later steps persist volume, EQ, layout… the same way.

## 5. Audio threading model (step 2)

Implemented in phase 2.1 (✅), gapless in 2.3 (✅) — see ADR-0011 and ADR-0013:

```
UI thread                       decoder thread (1 per file)            device callback (real-time)
PlayerController ──> AudioEngine ─ atomics ─>  IDecoder ──> RingBuffer ──────> volume · balance · fade ──> device
   (QTimer 30 Hz polls state/position)        (SPSC, ~1.4 s)    ▲                       │
                                                                └── flush on seek ◀─────┘ (callback is the only reader)
```

1. ✅ Decoder thread fills a lock-free ring buffer; at the end of a file it moves on to the *prepared* next track by itself.
2. ✅ The audio callback (real-time: no allocation, no locks) applies the equaliser (4.1, ADR-0021), then — after the analysis tap — volume
   and balance. The tap sits behind the EQ, so the display shows the equalised sound but does not follow the volume knob.
3. ✅ **Analysis (2.5)** — see below: the callback copies what it plays into a second lock-free ring (the *tap*), an analysis
   thread runs the FFT, the UI reads the latest result once per frame.
4. ✅ UI → engine commands are atomics (state, volume, balance, seek target + counters) rather than a message queue:
   enough for transport. Gapless added one mutex (`m_nextMutex`) between the control and decoder threads only; the callback
   still never locks. A command queue can replace all this if the command set grows further.

### Equaliser (phase 4.1, ADR-0021)

```
control thread ── setEqualizer ──> atomics (enabled, preamp, 10 gains) + version ──┐
                                                                                   ▼
ring read ─> Equalizer::process (preamp → 10 peaking biquads, cross-faded with the dry signal) ─> tap ─> volume · balance · fade
```

- `Equalizer` (`src/audio/Equalizer.{h,cpp}`, Qt-free): `setSettings` / `setSampleRate` from the control thread, `process` / `reset` from the
  callback. The callback re-reads the atomics when the version counter moved; gains then *ramp* (400 dB/s) and the coefficients are recomputed
  every 32 frames while a gain moves. State is double precision (TDF2); disabled and settled it does not touch the samples (bit-exact).
- `reset()` on a seek flush and on a device change (filters remember the audio before the jump); the sample rate follows the device
  (`setSampleRate` at open / `changeManualSampleRate`), the settings stay.
- `Equalizer::responseDb(settings, hz, rate)` = the same coefficients as the audio path: the response curve of 4.2 is drawn from it.

### Equaliser UI (phase 4.2, ADR-0022)

```
EqualizerModule ─ PulseTextButton ON / AUTO / Reset / PRESETS ─┐                      ┌─> AudioEngine::setEqualizer (effective preamp)
   │            ─ PulseSlider (vertical) ×11 ─ moved ─┴> EqualizerController ─┼─> curve (QList<double>, 81 samples) ─> Shape polyline
   │                                                     (Pulse.Ui singleton)  └─> changed() ─ main ─> Settings.setEqualizer ─ 400 ms ─> pulse.ini
   │   PRESETS ─ PulseMenu / save dialog ─> apply / save / delete ─> EqualizerController ─> UserPresetStore ─> eq-presets.json (JSON, atomic)
   └ readout (own line): the slider hovered / focused / dragged, else the preset in use
Settings.equalizerVisible ──> Main.qml (module shown, window height) · PlayerModule button · View ▸ Equalizer / Alt+G (PlayerActions.equalizer)
```

- `EqualizerController` (`src/ui/`): `enabled`, `autoPreamp`, `preamp` (user's), `effectivePreamp` (sent), `bands`, `frequencies`, `rangeDb`,
  `curve`; `setBand` / `reset` invokable, `restore` for start-up. AUTO = minus the loudest boost of the bands; the curve is the bands alone.
  It drives `PlayerController::engine()` (like `SpectrumProvider`) and must be destroyed before the player.
- The module owns no state: sliders bind to the controller and only report `moved`. Hover / focus / drag of a slider feeds the read-out
  (`inspected`), AUTO (preamp disabled) switches the read-out to the computed preamp.

- Presets (phase 4.3, ADR-0023): `EqualizerController` gets `builtInPresets` (ids), `userPresets` (names), `currentBuiltInPreset` /
  `currentUserPreset` (deduced from the gains), `applyBuiltInPreset` / `applyUserPreset` / `saveUserPreset` / `deleteUserPreset` /
  `checkPresetName`, and `setPresetStore` (the application owns the `settings::UserPresetStore`, in `src/settings/EqualizerPresets.{h,cpp}`,
  which also holds the built-in table). Names of the built-in presets are translated in `EqualizerModule.qml`.

### Playlist (phase 5.1, ADR-0024)

```
PlayerController ── owns ──> QStringList m_tracks + PlayQueue          removeTracks(rows) · reorderTracks(permutation)
      │ tracksReset / tracksInserted / tracksRemoved / tracksReordered (before queueChanged)        ▲
      ▼                                                                                            │ removeSelected · moveSelectedTo(slot)
PlaylistModel (QML singleton `Playlist`)  rows: title · duration · path · selected · current ───────┘
      │  selection per row · tags read lazily for displayed rows · currentRow follows queueChanged
      ▼
PlaylistModule ─ ListView (interactive: false) ─ delegate: "n. Artist – Title  m:ss"
                 TapHandler ×4 (Ctrl/Shift combinations) · DragHandler (rows) · WheelHandler · Keys (↑ ↓ Home End PgUp PgDn Del Enter Ctrl+A Esc)
Settings.playlistVisible ──> Main.qml (module shown, window height) · PlayerModule button · View ▸ Playlist / Alt+E (PlayerActions.playlist)
```

- `PlayQueue::remove(indices)` / `reorder(permutation)` keep the playing order (shuffle history included) and relabel the tracks. After the
  current track is removed the queue is in a "gap" state (`currentRemoved()`): `next` / `previous` step over the gap. The controller keeps
  playing a removed track (its `TrackRef` has `index = -1`) and `currentIndex` is -1 until another track is loaded.
- `PlaylistModel` reads tags the first time a row's text or duration is asked for (`QAbstractListModel::data`, cached per row) so a long list
  costs only what is on screen; it tells the views about edits with proper row signals (`layoutChanged` for a move) and is checked with
  `QAbstractItemModelTester`.

### Adding files and folders (phase 5.2, ADR-0025)

```
FileDialog (Open / Add) ─┐
FolderDialog (Open / Add)┼─> PlayerController.openMedia(urls, audioOnly) · addMedia(urls, audioOnly)
MediaDropArea (drop) ────┤        │  local paths ──> playlist::expandPaths(paths, audioOnly, ScanLimits)
pulse [files…] (main.cpp)┘        │                    folder: files first, then sub-folders, natural order, no hidden, links guarded
                                  ▼
                       setQueue(...) + play()   /   enqueue(...) (+ playIndex(first) when nothing was loaded)  ──> tracks* signals ──> PlaylistModel
```

- `expandPaths` is pure Qt Core (`src/playlist/MediaFiles.{h,cpp}`); `ExpandResult` carries the files, the number of ignored entries and
  whether the 20 000-file limit cut the scan. The controller turns "nothing found" and "cut short" into `errorString`.
- Dialogs live in `Main.qml`; `PlaylistModule` (Add ▾ menu) and `PlayerActions` (File menu) only emit requests. `MediaDropArea` is a `DropArea`
  with a frame; it passes `audioOnly = true`.

### Playlist files, sort, total time, persistence (phase 5.3, ADR-0026)

```
open / add / drop / argument ──> expandPaths ──> a .m3u / .m3u8 / .pls among the paths is replaced by the existing files it lists
                                                  (playlist::readPlaylist: parse only; skippedInPlaylists counts what could not be queued)
File ▸ Save playlist… · List ▸ Save… ──> Main.qml saveDialog ──> Playlist.save(url) ──> titles + lengths of the rows
                                                  ──> PlayerController.savePlaylist(url, entries) ──> playlist::writePlaylist (QSaveFile)
List ▸ Sort by… / Reverse / Randomize ──> PlaylistModel.sortBy / reverse / randomize ──> one permutation ──> PlayerController.reorderTracks
PlaylistModel: 10 ms timer reads the tags nobody asked for (5 ms slices) ──> totalSeconds · totalComplete ──> footer "Total 48:12(+)"

tracks* signals ──> PlaylistPersistence (800 ms after the last edit, and at destruction) ──> $CONFIG/PULSE/playlist.m3u8 (paths only)
start-up: PlaylistPersistence.restore() ──> PlayerController.restoreTracks(paths)   (nothing loaded, nothing played, missing files kept)
shuffle / repeat ⇄ Settings (playlist/shuffle, playlist/repeat), wired in main.cpp
```

- `PlaylistFile` is pure Qt Core: `readPlaylist` / `parsePlaylist` (UTF-8 else Latin-1, relative entries resolved, streams counted as ignored, no
  existence check), `writePlaylist` / `serializePlaylist` (UTF-8, relative below the playlist's folder, atomic). `MediaFiles` calls it for the
  playlist files among the paths it expands and only then checks that the entries exist.

### Spectrum analysis (phase 2.5, ADR-0015)

```
device callback ──(tap: SPSC ring, 340 ms)──> analysis thread (10 ms) ──(mutex, ~600 floats)──> SpectrumProvider (QML `Spectrum`)
 (only when enabled)                          SpectrumService + SpectrumAnalyzer              QTimer 60 Hz, only when shown & sound
```

- `AudioEngine`: `setAnalysisEnabled`, `readAnalysisFrames` (one consumer), `clearAnalysis`, `analysisSampleRate`. The tap is
  taken *after* the ring read and *before* volume / balance / fade: the picture does not follow the volume knob. Off by default:
  the callback then copies nothing. When nobody reads, the newest frames are dropped (never blocks).
- `SpectrumAnalyzer` (pure, Qt-free, deterministic): mono mix → circular window of `fftSize` samples → periodic Hann → KissFFT
  real FFT → amplitude of the sine behind each bin (a full-scale sine is 0 dBFS) → per bar: max over its bins (interpolated when
  the bar is narrower than a bin) on a log frequency axis → dB, tilt (+3 dB/octave around 1 kHz) → `[minDb, maxDb]` mapped to
  0..1 → instant rise, fall `smoothing^(dt·60)`, snapped to 0 below 0.002. The newest `scopeSize` samples are published as the
  oscilloscope waveform.
- `SpectrumService`: the analysis thread. Inactive (default) = tap off, thread asleep. Each step pulls the tap, pushes it to the
  analyzer, publishes a `SpectrumFrame{bands, waveform, sequence}` under a mutex. No audio for > 0.1 s while "playing", or any
  empty step while paused / stopped → silence is fed so that the bars fall instead of freezing. A change of the engine's sample
  rate (new output device) reconfigures the analyzer and drops the stale tap. `process(dt)` is public so tests drive it without
  the thread.
- `SpectrumProvider` (`Pulse.Ui`, QML singleton `Spectrum`): `enabled` (set by the view from its visibility), `bands`,
  `waveform`, `running`, and the presentation settings (`bandCount`, `fftSize`, `smoothing`, `minFrequency`, `maxFrequency`).
  It activates the service only while `enabled` and (playing or bars still moving); at rest it stops the timer and the thread.

Decoding (phase 2.2, ADR-0012): `openDecoder()` runs shared checks (exists, regular file, non-empty, readable), tries the FFmpeg
decoder first (`FfmpegDecoder.cpp`: demux → decode → `swresample` to stereo float at the device rate, `file:` protocol only), then
falls back to miniaudio's WAV/FLAC/MP3 decoders. Failures carry a `LoadError` (`NotFound`, `Unreadable`, `Unsupported`, `NoAudio`,
`DeviceUnavailable`) that `PlayerController` turns into a translated message. Tags are read separately by `pulse_metadata`
(`readMetadata(path)`), on the UI thread at `open()`; a file with unreadable tags still plays.

`AudioEngine` states: `Stopped` / `Playing` / `Paused`. `load()` opens the file first and replaces the current one only
on success. End of the last track → state `Stopped`, `consumeFinished()` true once; `PlayerController` then rewinds and emits
`finished()`.

### Queue and gapless (phase 2.3, ADR-0013)

```
PlayerController ── owns ──> QStringList tracks + PlayQueue (order: next/prev, shuffle, repeat)
      │ scheduleNext(): "after this one, play X"            ▲ syncTrack(): engine.currentSerial() changed → advance queue
      ▼                                                      │
AudioEngine.prepareNext(path) ─ m_next (mutex) ─> decoder thread ── at EOF of the current track:
                                                     swap decoders, push a TrackBoundary{ringIndex, serial, length}
                                                                │ SpscQueue (8)
                         device callback ◀──────────────────────┘ crossing the boundary: position := 0, duration, currentSerial := serial
```

- **Gapless** = the decoder keeps writing into the same ring: the first frame of track B follows the last frame of track A.
  Nothing is flushed. The callback learns about the change from a `TrackBoundary` (absolute ring index → exact frame).
- **Commit protocol.** `prepareNext` (control thread) fills the `m_next` slot, under `m_nextMutex` (never taken by the callback).
  The decoder thread takes it at the end of the current track and publishes `committedSerial`; until the callback crosses the
  boundary (`currentSerial == committedSerial` again) the engine is "committed". While committed, `prepareNext` / `cancelNext`
  answer *too late* and change nothing, so the controller keeps following what the engine decided.
- **Seek or stop inside that window** (the last ≤ 1.4 s of a track, successor already decoding): the finished decoder is kept
  (`m_previous`); the seek swaps back to it, the successor is rewound into the slot, and the flush re-labels the callback's
  position with the right track. Seeking therefore never lands in the wrong file.
- **End of playback.** With nothing prepared the decoder does *not* give up at once: it waits until ≤ 50 ms of audio remain
  (`kSealMs`), so a successor can be prepared during the whole playback of the track, even a file shorter than the ring, and
  pausing never ends anything. Then it "seals" (`m_eof`) and the callback raises `finished`.
- **Fallback.** If the successor cannot be prepared (unreadable file) or the queue changed at the last moment, playback ends
  as above and `PlayerController` loads the next track normally (a short gap), skipping files that cannot be opened.
- **Tests without a device:** `EngineOptions::manualSampleRate` makes the engine render only on `renderOffline()`, called by
  the test thread (which then *is* the real-time thread): `test_gapless` checks every sample around the joins.

## 6. Conventions

- **Language:** code, comments and commits in English; user-facing strings via `qsTr` / Qt translations (FR + EN).
- **C++:** C++20; formatting by `.clang-format` (4 spaces, 100 columns); classes `PascalCase`, methods
  `camelCase`, members `m_`; one file per class, named after it; no exceptions in real-time code.
- **Warnings:** `-Wall -Wextra -Wpedantic` (`/W4` on MSVC); `PULSE_WARNINGS_AS_ERRORS=ON` in presets and CI.
- **QML:** components in `PascalCase`; no hard-coded colours/paths (everything through `Theme`, phase 1.3);
  every user-visible string goes through `qsTr()`.
- **Placeholders:** unfinished work is marked `TODO(phase X.Y)`.
- **Commits:** Conventional Commits. One short-lived branch per phase.
- **Licenses:** every dependency listed in `docs/THIRD_PARTY.md` (created when the first third-party library is added).
  Qt, FFmpeg, TagLib and KF6 are LGPL and dynamically linked.
- **Application ID:** `org.pulseplayer.Pulse` (provisional, to confirm before step 11).

### Output device (phase 2.4, ADR-0014)

```
Settings.outputDevice ("audio/outputDevice") ──main──> EngineOptions.outputDeviceId ──> AudioEngine ── miniaudio context/device
        ▲                                                                                  ▲  outputDevices() / setOutputDevice(id)
        └── PlayerController.outputDeviceChosen(id)  ◀── QML: PlayerController.setOutputDevice(id)      (outputLost() polled at 30 Hz)
```

- `AudioEngine::outputDevices()` → `{ id, name, isDefault }` (id = `"<backend>:<hex>"`); `PlayerController.outputDevices` adds a
  first "System default" entry (empty id) and is refreshed on demand (`refreshOutputDevices()`), not by hot-plug events.
- `setOutputDevice(id)` works while playing: `suspend()` (close device, join decoder, note heard track + position + state) →
  `openDevice(id)` → `resume()` (reopen the file at the new rate with the **same serial**, seek, restore state). On failure the
  previous device / the system default is restored. See the ADR for the failure and fallback rules.
- Threading: still one control thread; the callback is never running while the pipeline is rebuilt (the device is closed first),
  so no new synchronisation is needed.

### Idle cost (phase 11.1, ADR-0049)

- **The output device rests.** `PlayerController` restarts a 5 s single-shot timer on every refresh that finds the engine not
  playing (paused, stopped, no file: also at start-up); when it fires, `AudioEngine::parkOutput()` stops the miniaudio device
  (`ma_device_stop`). `play` / `seek` / `stop` / `load` call `ensureOutputRunning()` first (a seek flush is served by the callback,
  which the decoder thread waits for). Control thread only, so no lock; `outputLost()` is false while parked. A paused PULSE costs 0 %
  (it was ≈ 2 %: the PipeWire / PulseAudio worker waking for silence).
- **The decoder thread sleeps by what can change.** Ring full while playing: 20 ms (the ring holds ≈ 1.4 s); paused / stopped / sealed:
  100 ms; manual (test) mode keeps 5 ms. The wait has a predicate (quit, seek) read under the lock `wakeDecoder()` takes before
  notifying, so a wake-up cannot be lost.
- **Frames.** `SpectrumView` draws on the analysis' frames (≈ 60 Hz); a falling cap with no analysis running asks for its own frame
  through a 16 ms single-shot timer, never `update()` from `updatePaintNode` (that ran at the screen's refresh rate: ≈ 100 fps here).
  `PulseSlider` rounds handle / fill to whole device pixels, so a moving position redraws the window ≈ once a second instead of 30 times.
- **Memory.** `core::releaseFreedMemory()` (`malloc_trim`, glibc only) runs 2 s after each library scan.


### Accessibility, interface size, reduced motion (phase 11.2, ADR-0050)

- **Interface size.** `Settings.interfaceScale` (percent; `Settings::kInterfaceScales`) → `main` sets `QT_SCALE_FACTOR` *before* `QGuiApplication`
  from `Settings::savedInterfaceScale(path)` (a read-only look at the file), unless the user's environment already sets it. Applied at the next start.
- **Reduced motion.** `Settings.reduceMotion` → `Theme::setReduceMotion` (connected in `main`) → `Theme.reduceMotion` / `Theme.animationMs` (0 while on).
  QML animations read one of the two; `MarqueeText` stops scrolling and elides.
- **Contrast.** `skins::contrastRatio()` (WCAG 2, `ThemeTokens.h`); `test_skincontrast` reads `skins/*/skin.json`.
- **Keyboard moves.** `ModuleHeader.keyArea` (a child of the name area, `enabled: stepsEnabled`) turns Alt+arrows into `moveStepped(dx, dy, alone)`,
  which each module forwards (as for `moveStarted`) and `Main.stepMove(id, …)` answers: stacked, `ModuleDock.step(id, ±1)` → `reordered`; detached,
  `WindowGroup.nudge(id, dx, dy, alone)`. `TitleBar` does the same for the player's window (`stepsEnabled` = detached layout).

### Window layout: modules, mini-player, placement, detached windows (phases 6.1 - 6.4, ADR-0027 - 0030)

```
Settings (layout/*)   layoutMode "stacked"|"mini"|"detached", moduleOrder, equalizer|playlist Visible / Shaded
                      window_<mode>/ screen, x, y, width, height          (WindowPlacement, one per mode;
                      window_equalizer|playlist/ the same for the module windows of the detached mode)
        ▲                                   ▲
Main.qml ── changeMode() ── WindowMemory (QML singleton, src/ui) ── resolvePlacement() (src/settings, pure)
 ├ stacked: TitleBar · PlayerMenuBar · PlayerModule · ModuleDock{ EqualizerModule, PlaylistModule }
 ├ mini:    MiniPlayer (strip, fixed 72 px high, own transport / seek / volume)
 └ detached: the window above without the dock, + DetachedWindow × 2 (the module items are re-parented into them)
                 WindowGroup (QML singleton, src/ui) ── dockedGroup() / snapOffset() (src/settings/WindowSnap, pure)
```

- **Stacked ⇄ mini** is one `Window` whose size limits and content change (`applyLimits`, `changeMode`). Sequence on a change:
  `WindowMemory.pause()` (old mode written) → new limits → `WindowMemory.mode` → `WindowMemory.restore(defaultSize)`.
- **`WindowMemory`** follows the window (400 ms after the last move or resize, and at exit), never writes a maximized, minimized or hidden
  window, and keeps the placement of each mode apart. The position is saved **relative to its screen** (name + offset). On **Wayland** only
  the size is kept (`positioning` is false: a client can neither know nor choose its place).
- **`resolvePlacement`** (no Qt Gui, tested with invented screen arrangements): saved size bounded by the mode's limits and the screen;
  a vanished screen sends the window to the middle of the primary one; the window is pulled back entirely inside the available area;
  a screen without area (XWayland before its outputs exist) is ignored.
- The module flags moved from `equalizer/*`, `playlist/*` to `layout/*`; the old keys are still read and are removed when the new one is written.

#### Detached mode (phase 6.4, ADR-0030)

```
strip / title bar drag ──> Main.startMove(id) ──> WindowGroup.beginMove(id, shift)      QCursor::pos() at the start
        pointer moves  ──> Main.continueMove()──> WindowGroup.updateMove()
                             start rects + (cursor − start cursor) ──> snapOffset(group, others, screens) ──> setPosition()
        release        ──> Main.endMove()     ──> WindowGroup.endMove()
dockedGroup(rects, start)   windows whose edges touch (≤ 1 px, sharing some length), transitively; Shift = the window alone
```

- Module windows exist only while shown (`shown = detachedLayout && !changingMode && visible`); `WindowGroup.add/remove` follow their visibility, so a
  hidden or minimized window is neither moved nor snapped to. `restore(id, defaultSize, defaultPosition)` gives the remembered place or the one below the player.
- `Main.quitting` (set by the player's close and by Quit) tells the close Qt sends to every window at exit from a user's close of a module window.
