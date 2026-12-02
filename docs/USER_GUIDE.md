# PULSE — User guide

*Français : [USER_GUIDE.fr.md](USER_GUIDE.fr.md).*

PULSE is a music player made of **modules** stacked in one window: the player at the top, then the equalizer, the playlist, the library,
and a few extras you show when you want them. It works offline; nothing is sent anywhere unless you turn on the online lookup (see
[Privacy](#privacy)).

- [Install](#install) · [First start](#first-start) · [Playing music](#playing-music) · [The modules](#the-modules)
- [The library](#the-library) · [Skins](#skins) · [Your desktop](#your-desktop) · [Keyboard](#keyboard) · [Accessibility](#accessibility)
- [Where your data lives](#where-your-data-lives) · [Troubleshooting](#troubleshooting)

## Install

| System | Package | Notes |
|---|---|---|
| Windows 11 | `Pulse-<version>-windows-x64-setup.exe` | Installs for you alone, no administrator rights. **The installer is not signed**: SmartScreen may warn, choose *More info* then *Run anyway*. Run it again over an older version to update (your settings and library are kept). |
| Windows 11 | `Pulse-windows-x64-portable-<id>.zip` | Unzip anywhere (a USB stick works). Everything PULSE saves goes to a `data` folder beside `pulse.exe`. Delete the file `pulse.portable` to use your Windows profile instead. |
| Fedora | `pulse-player-<version>.rpm` | `sudo dnf install ./pulse-player-*.rpm` |
| Any Linux | Flatpak `org.pulseplayer.Pulse` | `flatpak run org.pulseplayer.Pulse`. Your Music folder is visible to it; for another folder, add it from PULSE's folder picker. |

To remove PULSE, use *Installed apps* (Windows) or `sudo dnf remove pulse-player` / `flatpak uninstall org.pulseplayer.Pulse`.
Your settings and library are **kept** on purpose; the folders are listed under [Where your data lives](#where-your-data-lives).

## First start

PULSE opens with the player alone. Drop music files or a folder on it, or use **File ▸ Open files…** (`Ctrl+O`) /
**Open folder…** (`Ctrl+Shift+F`). The language follows your system; change it in **Options ▸ Language**.

## Playing music

- **Play, pause, stop, previous, next** with the buttons or `X`, `C`, `V`, `Z`, `B`. The arrows move 5 seconds back or forward (`←` `→`) and change the volume (`↑` `↓`); `M` mutes.
- **Seek** by clicking or dragging the progress slider. The balance slider sits beside the volume.
- **Shuffle** (`S`) and **Repeat** (`R`: off, whole list, one track). Tracks of an album play **without a gap**.
- The time counter shows the elapsed time; **Ctrl+T** (or *Options ▸ Show remaining time*) switches to the time left.
- **Formats:** MP3, MP2, FLAC, Ogg Vorbis, Opus, Speex, WAV, AIFF, AAC / M4A / M4B, ALAC, AC3, WMA, APE, WavPack, Musepack, TTA, Matroska audio, CAF, AU, DSF and DFF.
  **Playlists:** M3U, M3U8, PLS.
- **Audio output:** *Options ▸ Audio output* chooses the device; it can be changed while playing.
- **Visualization:** *View ▸ Visualization* shows the spectrum, an oscilloscope, or nothing. *Options ▸ Spectrum* sets the number of bars, the FFT size and the smoothing.

## The modules

Show or hide each one from the **View** menu or with `Alt` + a letter. The **⌃** button on a module's title bar **rolls it up** (and back out); drag the title bar to change the order of the stack
(or Tab to its title and press `Alt+↑` / `Alt+↓`).

| Module | Shortcut | What it does |
|---|---|---|
| Equalizer | `Alt+G` | 10 bands and a preamp, presets (Rock, Jazz, Classical, Bass boost…), your own presets, an *Auto* preamp that prevents clipping |
| Playlist | `Alt+E` | The queue. Double-click a track to play it; *Add* (files or a folder), *Remove* (`Delete`), *List* to sort, reverse, randomize or **save** the playlist |
| Library | `Alt+L` | Your music folders, searchable (see below) |
| Album art | `Alt+A` | The cover of the current track |
| Lyrics | `Alt+Y` | Lyrics read from the file's tags or from a `.lrc` / `.txt` file with the same name next to it; synchronized lyrics follow the music |
| Big clock | `Alt+B` | A large clock for the elapsed or remaining time |
| Waveform | `Alt+W` | The shape of the track; click to jump to a place in it |

**Mini player** (`Ctrl+Shift+M`): a small bar with the transport, the volume and the position. **View ▸ Separate windows** (Windows and X11 only, not Wayland)
turns the modules into free windows that snap to each other and to the screen edges. PULSE remembers what is shown, the order and the sizes.

## The library

Open the **Library** module, press **Add a folder…** and choose where your music is. PULSE reads the tags in the background; you can keep listening.

- **Search** is instant and ignores capitals and accents: type part of a title, an artist or an album.
- **Sources** on the left: all music, by artist, by album, and **smart views** — recently added, most played, last played, never played, history.
- **Play** replaces the playlist with the selected tracks (or the whole list when none is selected); **Add to playlist** appends.
- **Duplicates** lists tracks that share a title, an artist and a length. **Missing files** lists tracks whose file has gone; **Forget** removes them from the library.
- *Options ▸ Watch library folders* keeps the library up to date when files appear, change or disappear. **Rescan** does it by hand.
- Removing a folder from the library **never touches the files** on your disk.

## Skins

**View ▸ Skins…** lists the skins: *Glass Dark* (default), *Neon*, *Light* and *Retro*. Click one to apply it at once. You can make your own: a skin is a folder
(or a `.pulseskin` file) of plain data, never code — see [SKINS.md](SKINS.md). *Open skins folder* in the dialog shows where to put yours.

## Your desktop

- **Notification area icon** (*Options ▸ Notification area*): click to show or hide PULSE, middle-click to play or pause; you can make **closing the window keep PULSE running in the icon**.
- **Media keys and the desktop's media panel** work: MPRIS on Linux (KDE, GNOME), the system media controls on Windows, with title, artist and cover.
  *Global keyboard shortcuts* of PULSE itself are not available yet.
- **Notification when the track changes** (*Options ▸ Notification area*), off by default.
- **One PULSE only:** opening a file while PULSE runs sends it to the running window. From a terminal: `pulse song.flac`, `pulse --enqueue album/` to add instead of replacing,
  `pulse --new-instance` to start a second copy.
- **File types:** PULSE appears in *Open with* for audio files and playlists (Windows: also under *Default apps*; Windows does not let a program make itself the default).
  On Linux the file manager also offers *Add to the PULSE playlist*.

## Keyboard

`F1` shows this list inside PULSE.

| | |
|---|---|
| Open files / add files | `Ctrl+O` / `Ctrl+Shift+O` |
| Open folder / add folder | `Ctrl+Shift+F` / `Ctrl+Shift+D` |
| Save the playlist | `Ctrl+S` |
| Previous / play / pause / stop / next | `Z` / `X` / `C` / `V` / `B` |
| Back / forward 5 s | `←` / `→` |
| Volume up / down / mute | `↑` / `↓` / `M` |
| Shuffle / repeat | `S` / `R` |
| Remaining time | `Ctrl+T` |
| Equalizer, playlist, library, album art, lyrics, big clock, waveform | `Alt+G` `Alt+E` `Alt+L` `Alt+A` `Alt+Y` `Alt+B` `Alt+W` |
| Mini player | `Ctrl+Shift+M` |
| Minimize / maximize | `Ctrl+M` / `F11` |
| Keyboard shortcuts | `F1` |
| Quit | `Ctrl+Q` |
| Next / previous control | `Tab` / `Shift+Tab` |
| Open a menu | `Alt` + the underlined letter (English: File, Play, Options, View, Help; French: Fichier, Lecture, Options, Affichage, Aide) |
| Move a module up / down | `Alt+↑` / `Alt+↓` |
| Move a window (separate windows) | `Alt+arrows` (with `Shift`: this window only) |

## Accessibility

- **Everything works from the keyboard**: `Tab` visits every control in reading order, with a visible focus ring; sliders answer to the arrow keys, `Page Up/Down`, `Home` and `End`.
- **View ▸ Reduce animations** stops the sliding, the fades and the scrolling title. **View ▸ Reduce transparency** gives the window an opaque background.
- **Options ▸ Interface size** (100 % to 200 %, applied at the next start) enlarges text, icons and controls together. The system's display scaling is followed on its own.
- The four skins keep their text readable on their background (checked by the tests). Controls carry names and states for screen readers; a full pass with Orca or Narrator
  is still to be made (see the known limits).

## Privacy

No telemetry, no account, no update check. The **only** network use is *Options ▸ Online lookup*, **off until you turn it on** and explained before it starts:
it looks up lyrics (LRCLIB) and covers (MusicBrainz and the Cover Art Archive) of tracks that have none, sending the title, artist and album **tags**
(never a file name) and keeping the answer on your computer. PULSE never writes into your music files.

## Where your data lives

| | Linux | Windows | Portable |
|---|---|---|---|
| Settings | `~/.config/PULSE/pulse.ini` | `%APPDATA%\PULSE\pulse.ini` | `data\pulse.ini` |
| Library | `~/.local/share/pulse/library.db` | `%LOCALAPPDATA%\PULSE\library.db` | `data\library.db` |
| Your skins | `~/.local/share/pulse/skins` | `%APPDATA%\PULSE\skins` | `data\skins` |
| Covers and online answers (can be deleted) | `~/.cache/pulse` | `%LOCALAPPDATA%\PULSE` | `data\covers`, `data\online` |

In the Flatpak these are under `~/.var/app/org.pulseplayer.Pulse/`. To start from scratch, close PULSE and rename these folders.

## Troubleshooting

| Problem | What to try |
|---|---|
| Windows says the installer is from an unknown publisher | Expected: it is not signed. *More info* ▸ *Run anyway*. |
| A file does not play | It may be damaged or in an unsupported format; PULSE skips it and says why. Fedora's own FFmpeg (`ffmpeg-free`) is enough for every listed format. |
| No sound / wrong device | *Options ▸ Audio output*. |
| The background is not blurred | KDE: enable *Background blur* in the desktop effects; Windows: needs Windows 11 22H2 or later. It also disappears with *Reduce transparency*. |
| Separate windows, remembered window position | Not possible under Wayland (the compositor decides); the size is remembered. |
| The library does not find a folder in the Flatpak | Add it with the folder picker (it then gets access); other folders are not visible to the sandbox. |
| A skin is greyed out | The reason is written under its name. |
| The tray icon is missing | Some desktops (GNOME) need an extension to show notification-area icons. |

Report a problem or ask for a feature: <https://github.com/patboudrum/Pulse/issues>. Please give your system, how you installed PULSE and what you did.
