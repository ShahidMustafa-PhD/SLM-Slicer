; =============================================================================
; MarcSLM DMLS Slicer & Machine Control Suite — Inno Setup 6 Installer Script
; Packages the verified self-contained `MarcSLM_Install` tree (including all
; Qt6 DLLs/plugins, libmarcapi.dll, MarcControl.dll, SCANLAB RTC5 DLLs/firmware,
; OPC UA runtime, MSVC/MinGW runtimes, and User Guide README.txt) into a single
; novice-friendly Windows x64 setup executable.
; =============================================================================

#define MyAppName "MarcSLM Suite"
#define MyAppVersion "4.1.0"
#define MyAppPublisher "Shahid Mustafa"
#define MySlicerExeName "MarcSLM.exe"
#define MyMachineExeName "MarcSLM_Launcher.exe"
#define MyStageDir "..\MarcSLM_Install"

[Setup]
AppId={{8E4C7A91-5D3B-4E2F-9A61-3C8F20410D19}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\MarcSLM
DefaultGroupName={#MyAppName}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=dialog
AllowNoIcons=yes
CloseApplications=yes
RestartApplications=no
LicenseFile={#MyStageDir}\LICENSE.txt
InfoBeforeFile={#MyStageDir}\README.txt
OutputDir=..\dist
OutputBaseFilename=MarcSLM_Suite_Setup_{#MyAppVersion}_x64
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\bin\{#MySlicerExeName}
ChangesAssociations=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a &Desktop shortcut for MarcSLM Slicer"; GroupDescription: "Additional shortcuts:"
Name: "desktopmachineicon"; Description: "Create a Desktop shortcut for MarcSLM &Machine Control"; GroupDescription: "Additional shortcuts:"; Flags: unchecked
Name: "marcassn"; Description: "Associate &.marc slice files with MarcSLM Machine Control"; GroupDescription: "File associations:"

[Files]
; Package the entire verified self-contained MarcSLM_Install directory (binaries, Qt plugins,
; libmarcapi.dll, MarcControl.dll, RTC5DLLx64.dll, RTC5DLL.dll, RTC5Dat.dat, RTC5Out.out,
; RTC5RBF.rbf, open62541.dll, MSVC/MinGW runtimes, qt.conf, README.txt, USER_GUIDE.md)
Source: "{#MyStageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
; Start Menu shortcuts (both Slicer and standalone Machine Control + User Help Guide)
Name: "{group}\MarcSLM Slicer"; Filename: "{app}\bin\{#MySlicerExeName}"; WorkingDir: "{userdocs}\MarcSLM"; Comment: "MarcSLM 3D DMLS Build Processor & Multi-Format Slicer"
Name: "{group}\MarcSLM Machine Control"; Filename: "{app}\bin\{#MyMachineExeName}"; WorkingDir: "{app}\bin"; Comment: "MarcSLM Real-Time SCANLAB RTC5 / OPC UA Machine Control & 3D Simulator"
Name: "{group}\MarcSLM User Guide (README)"; Filename: "{app}\README.txt"; Comment: "MarcSLM End-User Help & Quick Reference"
Name: "{group}\Uninstall MarcSLM Suite"; Filename: "{uninstallexe}"

; Optional Desktop shortcuts
Name: "{autodesktop}\MarcSLM Slicer"; Filename: "{app}\bin\{#MySlicerExeName}"; WorkingDir: "{userdocs}\MarcSLM"; Tasks: desktopicon
Name: "{autodesktop}\MarcSLM Machine Control"; Filename: "{app}\bin\{#MyMachineExeName}"; WorkingDir: "{app}\bin"; Tasks: desktopmachineicon

[Dirs]
; Pre-create writable user workspace under Documents\MarcSLM
Name: "{userdocs}\MarcSLM"
Name: "{userdocs}\MarcSLM\OutPut"
Name: "{userdocs}\MarcSLM\Configs"
Name: "{userdocs}\MarcSLM\Projects"

[Registry]
; Optional .marc slice file association -> opens directly in MarcSLM Machine Control
Root: HKA; Subkey: "Software\Classes\.marc"; ValueType: string; ValueName: ""; ValueData: "MarcSLM.SliceFile"; Flags: uninsdeletevalue; Tasks: marcassn
Root: HKA; Subkey: "Software\Classes\MarcSLM.SliceFile"; ValueType: string; ValueName: ""; ValueData: "MarcSLM Laser Scan Slice File"; Flags: uninsdeletekey; Tasks: marcassn
Root: HKA; Subkey: "Software\Classes\MarcSLM.SliceFile\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\{#MyMachineExeName},0"; Tasks: marcassn
Root: HKA; Subkey: "Software\Classes\MarcSLM.SliceFile\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\{#MyMachineExeName}"" --slice-file ""%1"""; Tasks: marcassn

[Run]
Filename: "{app}\README.txt"; Description: "Open MarcSLM User Help Guide (README.txt)"; Flags: postinstall shellexec skipifsilent unchecked
Filename: "{app}\bin\{#MySlicerExeName}"; Description: "Launch MarcSLM Slicer now"; WorkingDir: "{userdocs}\MarcSLM"; Flags: nowait postinstall skipifsilent
