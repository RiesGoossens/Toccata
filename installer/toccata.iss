; Makes Toccata-x.y.z-Setup.exe from the folder that `pixi run package` puts in dist/Toccata.
;   iscc /DAppVersion=1.0.0 /DAppFolder=<that folder> /O<output folder> installer\toccata.iss
; The build tries it out with installer/test.ps1.

#ifndef AppVersion
  #error Give the version with /DAppVersion=1.0.0
#endif
#ifndef AppFolder
  #define AppFolder "..\dist\Toccata"
#endif

[Setup]
; Never change the AppId: it is how a newer version finds the older one.
AppId={{7B0E0C52-5D0B-4B43-9A3C-2B6A1F3D8E47}
AppName=Toccata
AppVersion={#AppVersion}
AppVerName=Toccata {#AppVersion}
AppPublisher=Ries Goossens
AppPublisherURL=https://github.com/RiesGoossens/Toccata
AppSupportURL=https://github.com/RiesGoossens/Toccata/issues
AppUpdatesURL=https://github.com/RiesGoossens/Toccata/releases
VersionInfoVersion={#AppVersion}
OutputBaseFilename=Toccata-{#AppVersion}-Setup
SetupIconFile=..\resources\logo\toccata.ico
UninstallDisplayIcon={app}\Toccata.exe
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
; For this user only, so Windows asks for no administrator password.
PrivilegesRequired=lowest
DefaultDirName={autopf}\Toccata
; An update removes files in this folder, so it must be Toccata's own. The zip can go anywhere.
DisableDirPage=yes
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Windows 10, version 1809: the oldest that Qt supports.
MinVersion=10.0.17763
ChangesAssociations=yes
; src/app/main.cpp holds this while the app is open. Setup and uninstall then ask the user to close it,
; so that no unsaved work is lost. They never close it themselves.
AppMutex=ToccataIsOpen
CloseApplications=no

[Tasks]
Name: desktopicon; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[InstallDelete]
; What an older version had and this one may not. Scores and settings are never in this folder.
Type: filesandordirs; Name: "{app}\plugins"; Check: IsUpdate
Type: filesandordirs; Name: "{app}\qml"; Check: IsUpdate
Type: filesandordirs; Name: "{app}\licenses"; Check: IsUpdate
Type: files; Name: "{app}\*.dll"; Check: IsUpdate

[Files]
Source: "{#AppFolder}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Toccata"; Filename: "{app}\Toccata.exe"
Name: "{autodesktop}\Toccata"; Filename: "{app}\Toccata.exe"; Tasks: desktopicon

[Registry]
Root: HKA; Subkey: "Software\Classes\.toccata"; ValueType: string; ValueData: "Toccata.Score"; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\.toccata\OpenWithProgids"; ValueType: string; ValueName: "Toccata.Score"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\Toccata.Score"; ValueType: string; ValueData: "Toccata score"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\Toccata.Score\DefaultIcon"; ValueType: string; ValueData: "{app}\Toccata.exe,0"
Root: HKA; Subkey: "Software\Classes\Toccata.Score\shell\open\command"; ValueType: string; ValueData: """{app}\Toccata.exe"" ""%1"""

[Run]
Filename: "{app}\Toccata.exe"; Description: "{cm:LaunchProgram,Toccata}"; Flags: nowait postinstall skipifsilent

[Code]
function IsUpdate: Boolean;
begin
  Result := FileExists(ExpandConstant('{app}\Toccata.exe'));
end;
