; Inno Setup script of the PULSE installer (phase 11.3, ADR-0051). Built by .github/workflows/windows-package.yml:
;
;     ISCC.exe /DMyAppVersion=1.0.0 /DSourceDir=..\..\dist\Pulse packaging\windows\pulse.iss
;
; SourceDir is the staged application folder (pulse.exe, Qt, FFmpeg, plugins...), the same one the portable zip is made
; of. Installs for the current user, without administrator rights, unless the user picks "all users" in the first dialog.
; The settings, library and caches live in the user's profile and are NOT removed by the uninstaller.
;
; The list of file types below must stay equal to what the player reads (playlist/MediaFiles.cpp: audioExtensions(), plus
; the playlist formats): tests/unit/test_installerscript.cpp checks it, and that the shortcuts carry the application id.

#ifndef MyAppVersion
  #define MyAppVersion "1.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\Pulse"
#endif
#define MyAppName "PULSE"
#define MyAppExe "pulse.exe"
; The application id (core/AppInfo): the shortcuts carry it so that the taskbar button, the media flyout and the
; notifications are one application (platform/windows/AppUserModelId).
#define MyAppUserModelId "org.pulseplayer.Pulse"

[Setup]
AppId={{83D7FA9E-1B4C-4695-BFD5-A82ABCE7896D}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher=PULSE
AppPublisherURL=https://github.com/patboudrum/Pulse
AppSupportURL=https://github.com/patboudrum/Pulse/issues
DefaultDirName={autopf}\PULSE
DefaultGroupName=PULSE
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\..\dist
OutputBaseFilename=Pulse-{#MyAppVersion}-windows-x64-setup
SetupIconFile=..\..\resources\icons\app\pulse.ico
UninstallDisplayIcon={app}\{#MyAppExe}
UninstallDisplayName={#MyAppName}
LicenseFile=..\..\LICENSE
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no
ChangesAssociations=yes
VersionInfoVersion={#MyAppVersion}
VersionInfoDescription=PULSE media player setup

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"

[CustomMessages]
en.AssociateFiles=Make PULSE available for audio files and playlists (the "Open with" menu and Default apps)
fr.AssociateFiles=Proposer PULSE pour les fichiers audio et les listes de lecture (menu « Ouvrir avec » et Applications par défaut)
en.MediaFileType=PULSE media file
fr.MediaFileType=Fichier multimédia PULSE
en.AddToPlaylist=Add to the PULSE playlist
fr.AddToPlaylist=Ajouter à la liste de lecture de PULSE
en.AppDescription=A modern, skinnable music player
fr.AppDescription=Un lecteur de musique moderne et personnalisable par des thèmes

[Tasks]
Name: "associate"; Description: "{cm:AssociateFiles}"
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; A copy that is "portable" must never come out of the installer: the marker would send its data next to the program.
Source: "{#SourceDir}\*"; DestDir: "{app}"; Excludes: "pulse.portable"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExe}"; AppUserModelID: "{#MyAppUserModelId}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExe}"; AppUserModelID: "{#MyAppUserModelId}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExe}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent

[Registry]
; How files are opened: the "program id" PULSE.MediaFile, with the verbs "open" and "enqueue" (--enqueue adds to the playlist).
Root: HKA; Subkey: "Software\Classes\PULSE.MediaFile"; ValueType: string; ValueName: ""; ValueData: "{cm:MediaFileType}"; Flags: uninsdeletekey; Tasks: associate
Root: HKA; Subkey: "Software\Classes\PULSE.MediaFile\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExe},0"; Tasks: associate
Root: HKA; Subkey: "Software\Classes\PULSE.MediaFile\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExe}"" ""%1"""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\PULSE.MediaFile\shell\enqueue"; ValueType: string; ValueName: ""; ValueData: "{cm:AddToPlaylist}"; Tasks: associate
Root: HKA; Subkey: "Software\Classes\PULSE.MediaFile\shell\enqueue\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExe}"" --enqueue ""%1"""; Tasks: associate

; The program itself, for the "Open with" list.
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}"; ValueType: string; ValueName: "FriendlyAppName"; ValueData: "{#MyAppName}"; Flags: uninsdeletekey; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExe}"" ""%1"""; Tasks: associate

; What it offers to Windows' Default apps page (Windows does not let a program make itself the default).
Root: HKA; Subkey: "Software\PULSE"; Flags: uninsdeletekeyifempty; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "{#MyAppName}"; Flags: uninsdeletekey; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "{cm:AppDescription}"; Tasks: associate
Root: HKA; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "{#MyAppName}"; ValueData: "Software\PULSE\Capabilities"; Flags: uninsdeletevalue; Tasks: associate

; One entry per file type: in "Open with", in the types the program supports, and in its default-apps capabilities.
Root: HKA; Subkey: "Software\Classes\.mp3\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.mp2\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.flac\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.ogg\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.oga\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.opus\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.spx\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.wav\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.w64\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.m4a\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.m4b\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.aac\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.ac3\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.wma\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.ape\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.wv\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.mpc\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.tta\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.mka\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.aif\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.aiff\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.aifc\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.caf\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.au\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.dsf\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.dff\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.m3u\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.m3u8\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.pls\OpenWithProgids"; ValueType: string; ValueName: "PULSE.MediaFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".mp3"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".mp2"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".flac"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".ogg"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".oga"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".opus"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".spx"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".wav"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".w64"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".m4a"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".m4b"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".aac"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".ac3"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".wma"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".ape"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".wv"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".mpc"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".tta"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".mka"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".aif"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".aiff"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".aifc"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".caf"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".au"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".dsf"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".dff"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".m3u"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".m3u8"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Applications\{#MyAppExe}\SupportedTypes"; ValueType: string; ValueName: ".pls"; ValueData: ""; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mp3"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mp2"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".flac"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ogg"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".oga"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".opus"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".spx"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".wav"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".w64"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".m4a"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".m4b"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".aac"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ac3"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".wma"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ape"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".wv"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mpc"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".tta"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mka"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".aif"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".aiff"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".aifc"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".caf"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".au"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".dsf"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".dff"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".m3u"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".m3u8"; ValueData: "PULSE.MediaFile"; Tasks: associate
Root: HKA; Subkey: "Software\PULSE\Capabilities\FileAssociations"; ValueType: string; ValueName: ".pls"; ValueData: "PULSE.MediaFile"; Tasks: associate
