; CI only: installs one text file and one icon. Shows what Windows itself does when any installer runs.
[Setup]
AppId=blank-control
AppName=Blank Control
AppVersion=1
DefaultDirName={autopf}\Blank Control
DisableProgramGroupPage=yes
OutputBaseFilename=blank
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
[Files]
Source: "blank.iss"; DestDir: "{app}"
[Icons]
Name: "{autodesktop}\Blank Control"; Filename: "{sys}\notepad.exe"
Name: "{autoprograms}\Blank Control"; Filename: "{sys}\notepad.exe"
