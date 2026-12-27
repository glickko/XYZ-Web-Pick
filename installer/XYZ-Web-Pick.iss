; XYZ Web Pick v1.0.0 - Inno Setup 6 Installer Script

#define MyAppName "XYZ Web Pick"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "XYZ Project"
#define MyAppExeName "XYZ-Web-Pick.exe"
#define MyCliExeName "xyzpick.exe"
#define BuildDir "..\build\Release_Ready"

[Setup]
AppId={{7E8C91D4-4B2A-4F6E-9A1C-3D5E6F7A8B9C}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\XYZ Web Pick
DefaultGroupName={#MyAppName}
AllowNoIcons=yes
LicenseFile=..\LICENSE
OutputDir=..\release
OutputBaseFilename=XYZ-Web-Pick-v{#MyAppVersion}-Windows-x64-Setup
SetupIconFile=..\App\icon.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=dialog
ChangesEnvironment=yes
ChangesAssociations=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "registerbrowser"; Description: "Register XYZ Web Pick as a Windows Web Browser (for Default Apps)"; GroupDescription: "System Integration:"
Name: "addpath"; Description: "Add XYZ Web Pick to User PATH (enables 'xyzpick' and 'XYZ-Web-Pick' anywhere)"; GroupDescription: "System Integration:"
Name: "autostart"; Description: "Start silently in System Tray on Windows boot (--tray)"; GroupDescription: "System Integration:"
Name: "desktopicon"; Description: "Create a &Desktop shortcut"; GroupDescription: "Shortcuts:"; Flags: unchecked

[Files]
Source: "{#BuildDir}\XYZ-Web-Pick.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\xyzpick.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\_internal\*"; DestDir: "{app}\_internal"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: "Data\config.json,Data\browserpicker_backup.json"

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--manage"
Name: "{group}\Pick Link from Clipboard"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--clip"
Name: "{group}\Uninstall {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Parameters: "--manage"; Tasks: desktopicon

[Registry]
; Official Windows Browser Registration (HKLM when admin, HKCU when per-user)
Root: HKA; Subkey: "SOFTWARE\Classes\XYZWebPickURL"; ValueType: string; ValueName: ""; ValueData: "URL:XYZ Web Pick Protocol"; Flags: uninsdeletekey; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Classes\XYZWebPickURL"; ValueType: string; ValueName: "URL Protocol"; ValueData: ""; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Classes\XYZWebPickURL\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExeName},0"; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Classes\XYZWebPickURL\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""; Tasks: registerbrowser

Root: HKA; Subkey: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick"; ValueType: string; ValueName: ""; ValueData: "XYZ Web Pick"; Flags: uninsdeletekey; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExeName},0"; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"""; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "XYZ Web Pick"; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Instant zero-freeze URL router and app picker."; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick\Capabilities"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: "{app}\{#MyAppExeName},0"; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick\Capabilities\URLAssociations"; ValueType: string; ValueName: "http"; ValueData: "XYZWebPickURL"; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick\Capabilities\URLAssociations"; ValueType: string; ValueName: "https"; ValueData: "XYZWebPickURL"; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick\Capabilities\URLAssociations"; ValueType: string; ValueName: "ftp"; ValueData: "XYZWebPickURL"; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick\Capabilities\FileAssociations"; ValueType: string; ValueName: ".htm"; ValueData: "XYZWebPickURL"; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick\Capabilities\FileAssociations"; ValueType: string; ValueName: ".html"; ValueData: "XYZWebPickURL"; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick\Capabilities\FileAssociations"; ValueType: string; ValueName: ".xhtml"; ValueData: "XYZWebPickURL"; Tasks: registerbrowser
Root: HKA; Subkey: "SOFTWARE\RegisteredApplications"; ValueType: string; ValueName: "XYZWebPick"; ValueData: "SOFTWARE\Clients\StartMenuInternet\XYZWebPick\Capabilities"; Flags: uninsdeletevalue; Tasks: registerbrowser

; Silent tray startup
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "XYZWebPick"; ValueData: """{app}\{#MyAppExeName}"" --tray"; Flags: uninsdeletevalue; Tasks: autostart

[Run]
Filename: "{app}\{#MyAppExeName}"; Parameters: "--tray"; Description: "Launch XYZ Web Pick in System Tray"; Flags: nowait postinstall skipifsilent
Filename: "ms-settings:defaultapps?registeredAppMachine=XYZWebPick"; Description: "Open Windows Default Apps to set XYZ Web Pick as default browser"; Flags: shellexec nowait postinstall skipifsilent unchecked; Tasks: registerbrowser

[UninstallRun]
Filename: "{app}\{#MyAppExeName}"; Parameters: "--exit"; Flags: runhidden; RunOnceId: "StopXyzWebPick"

[Code]
const
  EnvKey = 'Environment';

procedure AddToUserPath(const NewDir: string);
var
  Paths: string;
begin
  if not RegQueryStringValue(HKEY_CURRENT_USER, EnvKey, 'Path', Paths) then
    Paths := '';
  if Pos(';' + Uppercase(NewDir) + ';', ';' + Uppercase(Paths) + ';') = 0 then
  begin
    if (Length(Paths) > 0) and (Paths[Length(Paths)] <> ';') then
      Paths := Paths + ';';
    Paths := Paths + NewDir;
    RegWriteExpandStringValue(HKEY_CURRENT_USER, EnvKey, 'Path', Paths);
  end;
end;

procedure RemoveFromUserPath(const TargetDir: string);
var
  Paths, UpperPaths, UpperTarget: string;
  P: Integer;
begin
  if not RegQueryStringValue(HKEY_CURRENT_USER, EnvKey, 'Path', Paths) then
    Exit;
  UpperPaths := ';' + Uppercase(Paths) + ';';
  UpperTarget := ';' + Uppercase(TargetDir) + ';';
  P := Pos(UpperTarget, UpperPaths);
  if P > 0 then
  begin
    Delete(Paths, P, Length(TargetDir));
    StringChangeEx(Paths, ';;', ';', True);
    if (Length(Paths) > 0) and (Paths[1] = ';') then Delete(Paths, 1, 1);
    if (Length(Paths) > 0) and (Paths[Length(Paths)] = ';') then Delete(Paths, Length(Paths), 1);
    RegWriteExpandStringValue(HKEY_CURRENT_USER, EnvKey, 'Path', Paths);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and WizardIsTaskSelected('addpath') then
    AddToUserPath(ExpandConstant('{app}'));
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
    RemoveFromUserPath(ExpandConstant('{app}'));
end;
