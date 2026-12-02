# Changelog

All notable changes to PULSE are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and versions follow [Semantic Versioning](https://semver.org/). The date of a release is written when it is tagged.

## [1.0.0] — first public release (not tagged yet)

The first version: everything below is new.

### Playing
- Audio engine with FFmpeg decoding and miniaudio output: MP3, MP2, FLAC, Ogg Vorbis, Opus, Speex, WAV, AIFF, AAC / M4A / M4B, ALAC, AC3, WMA, APE, WavPack, Musepack, TTA, Matroska audio, CAF, AU, DSF, DFF.
- Gapless playback, shuffle, repeat (off / list / one), seeking, volume, balance, choice of the output device (changeable while playing).
- Tags and audio properties through TagLib.
- Spectrum analyzer (FFT, smooth gradient bars, settable bar count, FFT size and smoothing) and oscilloscope.
- 10-band graphic equalizer with a preamp, an automatic anti-clipping preamp, built-in presets and your own.

### Interface
- One docked window of modules (player, equalizer, playlist, library, album art, lyrics, big clock, waveform seeker): show, hide, roll up, reorder; separate free windows with snapping (Windows and X11).
- Mini player; the layout, sizes and visible modules are remembered; several screens.
- Frameless window with a translucent glass look (KWin blur on KDE, acrylic on Windows 11).
- Four skins (Glass Dark, Neon, Light, Retro), hot-swapped, and a documented skin format (`docs/SKINS.md`): data only, never code; folders or `.pulseskin` archives; per-skin arrangement of the player.
- English and French; menus, shortcuts, `F1` shortcut list.

### Playlist, library, covers, lyrics
- Playlist: files, folders, drag and drop, M3U / M3U8 / PLS, sorting, total time, saved between sessions.
- Media library (SQLite): background incremental scanner, folder watching, instant accent-insensitive search, smart views (recent, most played, last played, never played, history), duplicates, missing files; tested with 50 000 tracks.
- Album art from the files (cached), shown in the player, playlist and library.
- Lyrics from tags (USLT / SYLT), synchronized `.lrc` files and `.txt` files.
- Optional online lookup of lyrics (LRCLIB) and covers (MusicBrainz, Cover Art Archive): **off until turned on**, with a consent dialog; nothing else uses the network.

### Desktop integration
- Notification-area icon (StatusNotifierItem on Linux, native on Windows), "closing keeps PULSE in the icon".
- MPRIS2 on Linux and the system media controls (SMTC) on Windows: media keys, title, artist, cover, progress.
- One running instance; `--enqueue`, `--new-instance`; "Open with" and the "Add to the PULSE playlist" action; desktop notification at each track.

### Accessibility and performance
- Complete keyboard navigation with a visible focus ring, keyboard moves of modules and windows, names and states for screen readers.
- Reduce animations, reduce transparency, interface size 100–200 %, HiDPI and mixed-density screens; skins checked for text contrast.
- Idle cost: the output device rests during a long pause, fewer frames in the background, memory handed back.

### Packages
- Windows 11: installer (Inno Setup, per user, no administrator rights, file-type registration, clean uninstall) and a portable zip (`pulse.portable`).
- Fedora: RPM `pulse-player`. Any Linux: Flatpak `org.pulseplayer.Pulse` (KDE runtime).
- Reproducible Windows dependencies (pinned vcpkg baseline).
- Documentation: user guide in English and French, skin guide, third-party notices, QA checklist.

### Known limits
- The Windows executable and installer are **not code-signed**: SmartScreen warns.
- No global keyboard shortcuts of its own yet (media keys work through MPRIS / SMTC).
- Wayland: no separate windows, no remembered window position (the compositor decides).
- A full screen-reader pass (Orca, Narrator) has not been done.
- Windows on ARM, AppImage, MSIX / winget and a Flathub listing are not provided yet.
- Winamp `.wsz` skins are not supported.
