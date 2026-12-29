; Compiled by scripts/package.sh with /DVersion and /DStage
[Setup]
AppId={{6E0B8C52-6E4E-4C0F-9B55-2B0F3A3D7C11}
AppName=Strymon Dual Control
AppVersion={#Version}
DefaultDirName={autopf}\Strymon Dual Control
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2

[Files]
Source: "{#Stage}\Standalone\*"; DestDir: "{app}"; Flags: recursesubdirs
Source: "{#Stage}\VST3\*"; DestDir: "{commoncf64}\VST3"; Flags: recursesubdirs

[Icons]
Name: "{autoprograms}\Strymon Dual Control"; Filename: "{app}\Strymon Dual Control.exe"
