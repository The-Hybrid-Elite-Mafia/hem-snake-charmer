; HEM Snake Charmer installer (Inno Setup 6). Installs the VST3 and the standalone, nothing else.
; AppId is permanent: changing it would leave two copies installed after an update.
[Setup]
AppId={{B4B7E0D3-52C8-4E0F-9C57-3D0A7C1E8F26}
AppName=HEM Snake Charmer
AppVersion={#AppVersion}
AppVerName=HEM Snake Charmer {#AppVersion}
AppPublisher=Hybrid Elite Mafia
DefaultDirName={autopf}\Hybrid Elite Mafia\HEM Snake Charmer
DisableProgramGroupPage=yes
DisableDirPage=yes
OutputDir=output
OutputBaseFilename=HEM-Snake-Charmer-Setup
SetupIconFile=..\app\resources\SnakeCharmer.ico
UninstallDisplayIcon={app}\HEM Snake Charmer.exe
UninstallDisplayName=HEM Snake Charmer
LicenseFile=..\LICENSE
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.19041
PrivilegesRequired=admin
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes

[Files]
Source: "{#Bin}\HEM Snake Charmer.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Bin}\fonts\*"; DestDir: "{app}\fonts"; Flags: ignoreversion
Source: "{#Bin}\art\panel-standalone.jpg"; DestDir: "{app}\art"; Flags: ignoreversion
Source: "{#Bin}\art\sheet.png"; DestDir: "{app}\art"; Flags: ignoreversion
Source: "{#Bundle}\*"; DestDir: "{commoncf64}\VST3\HEM Snake Charmer.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\LICENSE"; DestDir: "{app}\licenses"; DestName: "HEM-Snake-Charmer-GPLv3.txt"; Flags: ignoreversion
Source: "..\THIRD-PARTY.md"; DestDir: "{app}\licenses"; DestName: "THIRD-PARTY.txt"; Flags: ignoreversion
Source: "{#Vst3License}"; DestDir: "{app}\licenses"; DestName: "Steinberg-VST3-SDK-LICENSE.txt"; Flags: ignoreversion
Source: "{#AsioLicense}"; DestDir: "{app}\licenses"; DestName: "Steinberg-ASIO-SDK-LICENSE.txt"; Flags: ignoreversion
Source: "{#StbLicense}"; DestDir: "{app}\licenses"; DestName: "stb-LICENSE.txt"; Flags: ignoreversion

[Icons]
Name: "{autodesktop}\HEM Snake Charmer"; Filename: "{app}\HEM Snake Charmer.exe"; WorkingDir: "{app}"
Name: "{autoprograms}\HEM Snake Charmer"; Filename: "{app}\HEM Snake Charmer.exe"; WorkingDir: "{app}"

[Run]
Filename: "{app}\HEM Snake Charmer.exe"; Description: "Start HEM Snake Charmer"; Flags: postinstall nowait skipifsilent unchecked

; The standalone's remembered positions (%APPDATA%\HEM Snake Charmer) are Steven's: never touched here.

[Code]
// The uninstaller never pulls the program out from under an open window: it asks to close it first.
function InitializeUninstall(): Boolean;
begin
  Result := True;
  while Result and CheckForMutexes('HEM Snake Charmer is running') do
    Result := SuppressibleMsgBox('HEM Snake Charmer is open. Close it, then click OK.', mbInformation, MB_OKCANCEL, IDCANCEL) = IDOK;
end;
