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
; PrepareToInstall closes Perch itself first; Windows' Restart Manager is for anything else.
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
en.WillClose=Perch is open. Setup will close it now, and open it again when the update is done.
ar.WillClose=Perch مفتوح. سيغلقه برنامج الإعداد الآن، ثم يفتحه من جديد بعد التحديث.
en.LeftOpen=Perch is still open. Choose Exit Perch from its icon near the clock, then run Setup again.
ar.LeftOpen=ما زال Perch مفتوحًا. اختر Exit Perch من أيقونته بجوار الساعة، ثم شغّل برنامج الإعداد مرة أخرى.

; Listed one by one, so a data folder can never be packaged.
[Files]
Source: "{#Program}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Root}resources\QUICKSTART.txt"; DestDir: "{app}"; DestName: "README.txt"; Flags: ignoreversion
Source: "{#Root}resources\THIRD_PARTY_NOTICES.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autodesktop}\Perch"; Filename: "{app}\Perch.exe"
Name: "{autoprograms}\Perch"; Filename: "{app}\Perch.exe"

[Run]
Filename: "{app}\Perch.exe"; Description: "{cm:LaunchProgram,Perch}"; Flags: nowait postinstall skipifsilent; Check: not ClosedPerch

; Tasks and settings in %LOCALAPPDATA%\Perch are deliberately not mentioned anywhere: uninstalling keeps them.
[Code]
const
  WM_QUERYENDSESSION = $0011;
  WM_ENDSESSION = $0016;
  ENDSESSION_CLOSEAPP = 1;
  SMTO_ABORTIFHUNG = 2;
  PROCESS_QUERY_LIMITED_INFORMATION = $1000;

var
  { What each copy closed by Setup was started with, to open it the same way afterwards. }
  Reopen: TArrayOfString;

function FindWindowEx(Parent, After: HWND; ClassName: String; Title: Longint): HWND;
  external 'FindWindowExW@user32.dll stdcall';
function GetWindowThreadProcessId(Wnd: HWND; var ProcessId: DWORD): DWORD;
  external 'GetWindowThreadProcessId@user32.dll stdcall';
function SendMessageTimeout(Wnd: HWND; Msg: Cardinal; WParam, LParam: Longint; Flags, Timeout: Cardinal; var Answer: Longint): Longint;
  external 'SendMessageTimeoutW@user32.dll stdcall';
function OpenProcess(Access: DWORD; Inherit: BOOL; ProcessId: DWORD): THandle;
  external 'OpenProcess@kernel32.dll stdcall';
function QueryFullProcessImageName(Process: THandle; Flags: DWORD; Name: String; var Size: DWORD): BOOL;
  external 'QueryFullProcessImageNameW@kernel32.dll stdcall';
function CloseHandle(Handle: THandle): BOOL;
  external 'CloseHandle@kernel32.dll stdcall';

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

function ProgramOf(ProcessId: DWORD): String;
var
  Process: THandle;
  Size: DWORD;
  Name: String;
begin
  Result := '';
  Process := OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, False, ProcessId);
  if Process = 0 then
    Exit;
  Size := 1024;
  Name := StringOfChar(#0, Size);
  if QueryFullProcessImageName(Process, 0, Name, Size) then
    Result := Copy(Name, 1, Size);
  CloseHandle(Process);
end;

{ Perch's own arguments, from how Windows started it, always with --background so it reopens quietly. }
function ArgumentsOf(ProcessId: DWORD): String;
var
  Locator, Service, Found: Variant;
  Line: String;
  Quote: Integer;
begin
  Result := '';
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\CIMV2');
    Found := Service.Get('Win32_Process.Handle="' + IntToStr(ProcessId) + '"');
    if not VarIsNull(Found.CommandLine) then
      Line := Found.CommandLine;
  except
    Line := '';
  end;
  Line := Trim(Line);
  if Copy(Line, 1, 1) = '"' then begin
    Delete(Line, 1, 1);
    Quote := Pos('"', Line);
    if Quote > 0 then
      Result := Trim(Copy(Line, Quote + 1, Length(Line)));
  end else if Pos(' ', Line) > 0 then
    Result := Trim(Copy(Line, Pos(' ', Line) + 1, Length(Line)));
  if Pos('--background', Result) = 0 then
    Result := Trim('--background ' + Result);
end;

{ The main window of each Perch started from this folder. Copies started from elsewhere are left alone. }
function OpenWindows: TArrayOfString;
var
  Wnd: HWND;
  ProcessId: DWORD;
begin
  SetArrayLength(Result, 0);
  Wnd := 0;
  repeat
    Wnd := FindWindowEx(0, Wnd, 'Perch.MainWindow', 0);
    ProcessId := 0;
    if (Wnd <> 0) and (GetWindowThreadProcessId(Wnd, ProcessId) <> 0) and
      (CompareText(ProgramOf(ProcessId), ExpandConstant('{app}\Perch.exe')) = 0) then begin
      SetArrayLength(Result, GetArrayLength(Result) + 2);
      Result[GetArrayLength(Result) - 2] := IntToStr(Wnd);
      Result[GetArrayLength(Result) - 1] := ArgumentsOf(ProcessId);
    end;
  until Wnd = 0;
end;

function ClosedPerch: Boolean;
begin
  Result := GetArrayLength(Reopen) > 0;
end;

{ Perch is asked to close the way Windows asks at sign-out, so it saves and puts back a taskbar it hid.
  That also ends its taskbar helper, which has no window for the Restart Manager to ask, so before
  this an update could not close Perch while the dock was hiding the taskbar. }
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Windows: TArrayOfString;
  I, Waited: Integer;
  Answer: Longint;
begin
  Result := '';
  Windows := OpenWindows;
  if GetArrayLength(Windows) = 0 then
    Exit;
  if (Pos('/NOCLOSEAPPLICATIONS', Uppercase(GetCmdTail)) > 0) or
    (SuppressibleMsgBox(CustomMessage('WillClose'), mbInformation, MB_OKCANCEL, IDOK) <> IDOK) then begin
    Result := CustomMessage('LeftOpen');
    Exit;
  end;
  for I := 0 to GetArrayLength(Windows) div 2 - 1 do begin
    SendMessageTimeout(StrToInt(Windows[I * 2]), WM_QUERYENDSESSION, 0, ENDSESSION_CLOSEAPP, SMTO_ABORTIFHUNG, 5000, Answer);
    SendMessageTimeout(StrToInt(Windows[I * 2]), WM_ENDSESSION, 1, ENDSESSION_CLOSEAPP, SMTO_ABORTIFHUNG, 5000, Answer);
    SetArrayLength(Reopen, GetArrayLength(Reopen) + 1);
    Reopen[GetArrayLength(Reopen) - 1] := Windows[I * 2 + 1];
  end;
  Waited := 0;
  while InstalledCopyIsOpen and (Waited < 20000) do begin
    Sleep(250);
    Waited := Waited + 250;
  end;
  if InstalledCopyIsOpen then
    Result := CustomMessage('LeftOpen');
end;

procedure CurStepChanged(Step: TSetupStep);
var
  I, Code: Integer;
begin
  if Step = ssPostInstall then
    for I := 0 to GetArrayLength(Reopen) - 1 do
      Exec(ExpandConstant('{app}\Perch.exe'), Reopen[I], '', SW_SHOWNORMAL, ewNoWait, Code);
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
