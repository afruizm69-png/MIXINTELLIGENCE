; Instalador de MIX INTELLIGENCE para Windows x64 (Inno Setup 6.3+)
; Compilar:  ISCC.exe installer\MixIntelligence.iss   (tras build_windows.bat)

#define AppName    "MIX INTELLIGENCE"
#define AppVersion "1.0.0"
#define AppPublisher "Mix Intelligence"

[Setup]
AppId={{6B1E2F4A-9C3D-4E8B-A7F1-2D5C8E9B0A13}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
OutputDir=..\dist
OutputBaseFilename=MIX-INTELLIGENCE-{#AppVersion}-Windows-x64-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern
DisableProgramGroupPage=yes

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Types]
Name: "full";   Description: "Completa (VST3 + aplicación)"
Name: "custom"; Description: "Personalizada"; Flags: iscustom

[Components]
Name: "vst3";       Description: "Plugin VST3 (C:\Program Files\Common Files\VST3)"; Types: full custom
Name: "standalone"; Description: "Aplicación independiente (.exe)";                Types: full custom

[Files]
Source: "..\dist\MIX INTELLIGENCE.vst3\*"; DestDir: "{commoncf64}\VST3\MIX INTELLIGENCE.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\dist\MIX INTELLIGENCE.exe";    DestDir: "{app}"; Components: standalone; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\MIX INTELLIGENCE.exe"; Components: standalone
Name: "{autodesktop}\{#AppName}";  Filename: "{app}\MIX INTELLIGENCE.exe"; Components: standalone; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Crear acceso directo en el escritorio"; Components: standalone

[Run]
Filename: "{app}\MIX INTELLIGENCE.exe"; Description: "Abrir MIX INTELLIGENCE"; Components: standalone; Flags: nowait postinstall skipifsilent
