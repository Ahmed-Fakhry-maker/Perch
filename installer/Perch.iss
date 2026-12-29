; Perch installer. Build it with .\build.ps1 -Installer, which puts PerchSetup.exe in build\installer.
; AppId identifies Perch to Windows for updates and uninstalling. Never change it.
#define Root SourcePath + "..\"
#define Program Root + "build\Perch.exe"
#define Version GetStringFileInfo(Program, "ProductVersion")
#ifndef RunKey
  ; tools\verify-installer.py uses a disposable key instead.
  #define RunKey "Software\Microsoft\Windows\CurrentVersion\Run"
#endif

[Setup]
AppId={{6F0B5C6E-0B1B-4C0E-9C59-5D0B7E6C2A41}
AppName=Perch
AppVersion={#Version}
AppVerName=Perch {#Version}
AppPublisher=Perch
VersionInfoVersion={#Version}
; For this user only, so Windows never asks for an administrator password.
PrivilegesRequired=lowest
DefaultDirName={autopf}\Perch
DisableDirPage=yes
DisableProgramGroupPage=yes
MinVersion=10.0.14393
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern dynamic
; Follows the Windows language, and asks only when it is neither English nor Arabic.
ShowLanguageDialog=auto
SetupIconFile={#Root}resources\app.ico
UninstallDisplayIcon={app}\Perch.exe
UninstallDisplayName=Perch
; An update asks before closing the installed copy of Perch, then opens it again.
CloseApplications=yes
RestartApplications=yes
Compression=lzma2/max
SolidCompression=yes
OutputDir={#Root}build\installer
OutputBaseFilename=PerchSetup

; The privacy policy is shown before installing, as SignPath Foundation asks of signed software.
[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"; InfoBeforeFile: "privacy.en.txt"
Name: "ar"; MessagesFile: "compiler:Languages\Arabic.isl"; InfoBeforeFile: "privacy.ar.txt"

[CustomMessages]
en.StillOpen=Perch is still open. Choose Exit Perch from its icon near the clock, then choose Retry.
ar.StillOpen=ما زال Perch مفتوحًا. اختر Exit Perch من أيقونته بجوار الساعة، ثم أعد المحاولة.

; Listed one by one, so a data folder can never be packaged.
[Files]
Source: "{#Program}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Root}resources\QUICKSTART.txt"; DestDir: "{app}"; DestName: "README.txt"; Flags: ignoreversion
Source: "{#Root}resources\THIRD_PARTY_NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autodesktop}\Perch"; Filename: "{app}\Perch.exe"
Name: "{autoprograms}\Perch"; Filename: "{app}\Perch.exe"

[Run]
Filename: "{app}\Perch.exe"; Description: "{cm:LaunchProgram,Perch}"; Flags: nowait postinstall skipifsilent

; Tasks and settings in %LOCALAPPDATA%\Perch are deliberately not mentioned anywhere: uninstalling keeps them.
[Code]
{ Windows refuses to open a running program for writing. }
function InstalledCopyIsOpen: Boolean;
var
  Path: String;
  Stream: TFileStream;
begin
  Result := False;
  Path := ExpandConstant('{app}\Perch.exe');
  if FileExists(Path) then
    try
      Stream := TFileStream.Create(Path, fmOpenReadWrite or fmShareExclusive);
      Stream.Free;
    except
      Result := True;
    end;
end;

function InitializeUninstall: Boolean;
begin
  Result := True;
  while Result and InstalledCopyIsOpen do
    Result := SuppressibleMsgBox(CustomMessage('StillOpen'), mbError, MB_RETRYCANCEL, IDCANCEL) = IDRETRY;
end;

{ "Start with Windows" is written by Perch itself. Remove it only if it points to this copy. }
procedure CurUninstallStepChanged(Step: TUninstallStep);
var
  Command: String;
begin
  if (Step = usPostUninstall) and RegQueryStringValue(HKCU, '{#RunKey}', 'Perch', Command) and
    (CompareText(Command, '"' + ExpandConstant('{app}\Perch.exe') + '" --background') = 0) then
    RegDeleteValue(HKCU, '{#RunKey}', 'Perch');
end;
