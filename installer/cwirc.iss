; CWirc - Windows installer (Inno Setup 6)
;
; Installs CWirc for the IRC clients it finds, for the current user :
;   HexChat (64-bit) : %APPDATA%\HexChat\addons\cwirc.dll
;                      %APPDATA%\HexChat\addons\cwirc\  (control panel, extensions)
;   mIRC             : <mIRC settings folder>\cwirc\  (cwirc.dll, cwirc.mrc, control
;                      panel, extensions), and cwirc.mrc in mirc.ini's scripts
; The mIRC files match mIRC's own build (32 or 64-bit). The clients must be
; closed while installing. No administrator rights needed. Uninstalling leaves
; the settings (%APPDATA%\CWirc) alone.
;
; Built by the CMake "installer" target, or by hand from install trees :
;   ISCC /DAppVersion=2.0.0 /DSrcDir=. /DDistDir=dist [/DMirc32Dir=dist-x86\mirc]
;        installer\cwirc.iss
; DistDir is a 64-bit install tree (addons\ and mirc\) ; Mirc32Dir is the mirc\
; folder of a 32-bit one, for 32-bit mIRC.

#ifndef AppVersion
  #define AppVersion "2.0.0"
#endif
#ifndef SrcDir
  #define SrcDir ".."
#endif
#ifndef DistDir
  #define DistDir SrcDir + "\dist"
#endif
#ifndef OutDir
  #define OutDir "."
#endif

[Setup]
AppId={{2AC9D93C-3391-4D73-A96E-74742298B286}
AppName=CWirc
AppVersion={#AppVersion}
AppVerName=CWirc {#AppVersion}
AppPublisher=CWirc
DefaultDirName={userappdata}\CWirc
DisableDirPage=yes
DisableProgramGroupPage=yes
UsePreviousAppDir=no
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallFilesDir={userappdata}\CWirc\uninstall
UninstallDisplayName=CWirc {#AppVersion} (morse code for IRC)
OutputDir={#OutDir}
OutputBaseFilename=CWirc-{#AppVersion}-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
LicenseFile={#SrcDir}\COPYING
CloseApplications=no

[Files]
; HexChat
Source: "{#DistDir}\addons\cwirc.dll"; DestDir: "{code:HexChatAddons}"; Check: WantHexChat; Flags: ignoreversion
Source: "{#DistDir}\addons\cwirc\cwirc_frontend.exe"; DestDir: "{code:HexChatAddons}\cwirc"; Check: WantHexChat; Flags: ignoreversion
Source: "{#DistDir}\addons\cwirc\extensions\cw_practice.exe"; DestDir: "{code:HexChatAddons}\cwirc\extensions"; Check: WantHexChat; Flags: ignoreversion
Source: "{#SrcDir}\README.windows"; DestDir: "{code:HexChatAddons}\cwirc\doc"; DestName: "README-windows.txt"; Check: WantHexChat; Flags: ignoreversion
Source: "{#SrcDir}\README.usbkey"; DestDir: "{code:HexChatAddons}\cwirc\doc"; DestName: "README-usbkey.txt"; Check: WantHexChat; Flags: ignoreversion
Source: "{#SrcDir}\COPYING"; DestDir: "{code:HexChatAddons}\cwirc\doc"; DestName: "COPYING.txt"; Check: WantHexChat; Flags: ignoreversion

; mIRC, 64-bit build
Source: "{#DistDir}\mirc\*"; DestDir: "{code:MircCwirc}"; Check: WantMirc64; Flags: ignoreversion recursesubdirs
#ifdef Mirc32Dir
; mIRC, 32-bit build
Source: "{#Mirc32Dir}\*"; DestDir: "{code:MircCwirc}"; Check: WantMirc32; Flags: ignoreversion recursesubdirs
#endif
Source: "{#SrcDir}\README.windows"; DestDir: "{code:MircCwirc}\doc"; DestName: "README-windows.txt"; Check: WantMirc; Flags: ignoreversion
Source: "{#SrcDir}\README.usbkey"; DestDir: "{code:MircCwirc}\doc"; DestName: "README-usbkey.txt"; Check: WantMirc; Flags: ignoreversion
Source: "{#SrcDir}\COPYING"; DestDir: "{code:MircCwirc}\doc"; DestName: "COPYING.txt"; Check: WantMirc; Flags: ignoreversion

[UninstallDelete]
; Folders left behind, if empty
Type: dirifempty; Name: "{userappdata}\HexChat\addons\cwirc\extensions"
Type: dirifempty; Name: "{userappdata}\HexChat\addons\cwirc\doc"
Type: dirifempty; Name: "{userappdata}\HexChat\addons\cwirc"

[Messages]
FinishedLabelNoIcons=CWirc is installed.%n%nStart your IRC client, join a channel and type /CW to open the CWirc control panel.

[Code]
const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall';
  MircScript = 'cwirc\cwirc.mrc';

type
  TAnsiLines = array of AnsiString;	{ mirc.ini lines, as bytes }

var
  HexChatExe, MircExe, MircMachine, MircDir, UninstallMircDir: String;
  ClientsPage: TInputOptionWizardPage;
  HexChatIndex, MircIndex: Integer;

{ ---- Finding the clients ---- }

{ The CPU a program is built for, from its PE header : 'x64', 'x86' or '' }
function ExeMachine(Path: String): String;
var
  Data: AnsiString;
  PE, Machine: Integer;
begin
  Result := '';
  if not LoadStringFromFile(Path, Data) or (Length(Data) < $40) then
    Exit;
  PE := Ord(Data[$3D]) + Ord(Data[$3E]) * 256 + Ord(Data[$3F]) * 65536;
  if Length(Data) < PE + 6 then
    Exit;
  Machine := Ord(Data[PE + 5]) + Ord(Data[PE + 6]) * 256;
  if Machine = $8664 then
    Result := 'x64'
  else if Machine = $14C then
    Result := 'x86';
end;

{ Exe in a folder, if it's there }
function ExeIn(Dir, Exe: String): String;
begin
  Result := '';
  if (Dir <> '') and FileExists(AddBackslash(RemoveQuotes(Dir)) + Exe) then
    Result := AddBackslash(RemoveQuotes(Dir)) + Exe;
end;

{ Look through one uninstall key for a program's entry, by its name }
function FromUninstall(Root: Integer; Name, Exe: String): String;
var
  Names: TArrayOfString;
  I: Integer;
  Display, Loc: String;
begin
  Result := '';
  if not RegGetSubkeyNames(Root, UninstallKey, Names) then
    Exit;
  for I := 0 to GetArrayLength(Names) - 1 do
    if RegQueryStringValue(Root, UninstallKey + '\' + Names[I], 'DisplayName', Display) and
       (Pos(Lowercase(Name), Lowercase(Display)) = 1) and
       RegQueryStringValue(Root, UninstallKey + '\' + Names[I], 'InstallLocation', Loc) then
    begin
      Result := ExeIn(Loc, Exe);
      if Result <> '' then
        Exit;
    end;
end;

{ Where's a client's program ? '' if it doesn't seem to be installed }
function FindClient(Name, Folder, Exe: String): String;
begin
  Result := FromUninstall(HKLM64, Name, Exe);
  if Result = '' then Result := FromUninstall(HKCU, Name, Exe);
  if Result = '' then Result := FromUninstall(HKLM32, Name, Exe);
  if Result = '' then Result := ExeIn(ExpandConstant('{commonpf64}\') + Folder, Exe);
  if Result = '' then Result := ExeIn(ExpandConstant('{localappdata}\Programs\') + Folder, Exe);
  if Result = '' then Result := ExeIn(ExpandConstant('{commonpf32}\') + Folder, Exe);
end;

{ mIRC keeps its settings and scripts in %APPDATA%\mIRC, or next to mirc.exe
  for a portable install }
function FindMircDir(Exe: String): String;
begin
  Result := ExpandConstant('{userappdata}\mIRC');
  if not FileExists(Result + '\mirc.ini') and FileExists(ExtractFilePath(Exe) + 'mirc.ini') then
    Result := RemoveBackslash(ExtractFilePath(Exe));
end;

{ Is a program running ? (by its exe name) }
function IsRunning(ExeName: String): Boolean;
var
  Locator, Service, Found: Variant;
begin
  Result := False;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\CIMV2');
    Found := Service.ExecQuery('SELECT ProcessId FROM Win32_Process WHERE Name="' + ExeName + '"');
    Result := Found.Count > 0;
  except
  end;
end;

{ ---- What to install, for the [Files] section ---- }

function WantHexChat: Boolean;
begin
  Result := (HexChatIndex >= 0) and ClientsPage.Values[HexChatIndex];
end;

function WantMirc: Boolean;
begin
  Result := (MircIndex >= 0) and ClientsPage.Values[MircIndex];
end;

function WantMirc64: Boolean;
begin
  Result := WantMirc and (MircMachine = 'x64');
end;

function WantMirc32: Boolean;
begin
  Result := WantMirc and (MircMachine = 'x86');
end;

function HexChatAddons(Param: String): String;
begin
  Result := ExpandConstant('{userappdata}\HexChat\addons');
end;

function MircCwirc(Param: String): String;
begin
  Result := MircDir + '\cwirc';
end;

{ ---- mirc.ini : the [rfiles] section lists the scripts mIRC loads, as
  n0=..., n1=... The file is edited as bytes, to keep whatever else is in
  it as it is. ---- }

{ Split text into lines, without their line ends }
procedure SplitLines(Text: AnsiString; var Lines: TAnsiLines);
var
  N, P: Integer;
begin
  SetArrayLength(Lines, 0);
  N := 0;
  while Length(Text) > 0 do
  begin
    P := Pos(#10, Text);
    SetArrayLength(Lines, N + 1);
    if P = 0 then
    begin
      Lines[N] := Text;
      Text := '';
    end
    else
    begin
      Lines[N] := Copy(Text, 1, P - 1);
      Delete(Text, 1, P);
    end;
    if (Length(Lines[N]) > 0) and (Lines[N][Length(Lines[N])] = #13) then
      Lines[N] := Copy(Lines[N], 1, Length(Lines[N]) - 1);
    N := N + 1;
  end;
end;

function JoinLines(Lines: TAnsiLines): AnsiString;
var
  I: Integer;
begin
  Result := '';
  for I := 0 to GetArrayLength(Lines) - 1 do
    Result := Result + Lines[I] + #13#10;
end;

{ Is this an "nN=<our script>" line ? }
function IsOurScript(Line: String): Boolean;
var
  P: Integer;
begin
  P := Pos('=', Line);
  Result := (P > 1) and (Lowercase(Line[1]) = 'n') and
    (CompareText(Trim(Copy(Line, P + 1, Length(Line))), MircScript) = 0);
end;

{ Add the script to mirc.ini's [rfiles], unless it's there already }
procedure AddMircScript(Ini: String);
var
  Text: AnsiString;
  Lines, Kept: TAnsiLines;
  I, J, N, Section, Last, Highest, P: Integer;
  Line: String;
begin
  if not LoadStringFromFile(Ini, Text) then
    Text := '';
  SplitLines(Text, Lines);
  N := GetArrayLength(Lines);

  { Find [rfiles], its last nN= line and the highest N }
  Section := -1;
  Last := -1;
  Highest := -1;
  for I := 0 to N - 1 do
  begin
    Line := Trim(Lines[I]);
    if (Length(Line) > 0) and (Line[1] = '[') then
    begin
      if Section >= 0 then
        Break;
      if CompareText(Line, '[rfiles]') = 0 then
      begin
        Section := I;
        Last := I;
      end;
    end
    else if Section >= 0 then
    begin
      if IsOurScript(Line) then
      begin
        Log('mirc.ini already loads ' + MircScript);
        Exit;
      end;
      P := Pos('=', Line);
      if (P > 1) and (Lowercase(Line[1]) = 'n') then
      begin
        Last := I;
        if StrToIntDef(Copy(Line, 2, P - 2), -1) > Highest then
          Highest := StrToIntDef(Copy(Line, 2, P - 2), -1);
      end;
    end;
  end;

  if Section < 0 then
  begin
    { No [rfiles] yet : add it at the end }
    SetArrayLength(Lines, N + 2);
    Lines[N] := '[rfiles]';
    Lines[N + 1] := 'n0=' + MircScript;
  end
  else
  begin
    { Insert after the last script line }
    SetArrayLength(Kept, N + 1);
    J := 0;
    for I := 0 to N - 1 do
    begin
      Kept[J] := Lines[I];
      J := J + 1;
      if I = Last then
      begin
        Kept[J] := 'n' + IntToStr(Highest + 1) + '=' + MircScript;
        J := J + 1;
      end;
    end;
    Lines := Kept;
  end;

  ForceDirectories(ExtractFilePath(Ini));
  if SaveStringToFile(Ini, JoinLines(Lines), False) then
    Log('Added ' + MircScript + ' to ' + Ini)
  else
    Log('Could not write ' + Ini);
end;

{ Take the script out of mirc.ini's [rfiles] }
procedure RemoveMircScript(Ini: String);
var
  Text: AnsiString;
  Lines, Kept: TAnsiLines;
  I, J: Integer;
  Changed: Boolean;
begin
  if not LoadStringFromFile(Ini, Text) then
    Exit;
  SplitLines(Text, Lines);
  SetArrayLength(Kept, GetArrayLength(Lines));
  J := 0;
  Changed := False;
  for I := 0 to GetArrayLength(Lines) - 1 do
    if IsOurScript(Trim(Lines[I])) then
      Changed := True
    else
    begin
      Kept[J] := Lines[I];
      J := J + 1;
    end;
  SetArrayLength(Kept, J);
  if Changed then
    SaveStringToFile(Ini, JoinLines(Kept), False);
end;

{ ---- Waiting for programs to be closed ---- }

{ The files can't be replaced (nor mirc.ini changed) while the clients or
  CWirc's panel run : ask for them to be closed. A silent setup gives up
  instead (the message box would answer itself). }
function WaitForClose(Exe, Name: String): Boolean;
begin
  Result := True;
  while IsRunning(Exe) do
  begin
    if WizardSilent then
    begin
      Log(Name + ' is running : close it and run the setup again');
      SuppressibleMsgBox(Name + ' is running : close it and run the setup again.',
        mbError, MB_OK, IDOK);
      Result := False;
      Exit;
    end;
    if MsgBox(Name + ' is running. Please close it, then click OK.',
        mbInformation, MB_OKCANCEL) = IDCANCEL then
    begin
      Result := False;
      Exit;
    end;
  end;
end;

{ ---- Setup ---- }

function InitializeSetup: Boolean;
var
  Machine: String;
begin
  Result := True;

  HexChatExe := FindClient('HexChat', 'HexChat', 'hexchat.exe');
  if HexChatExe <> '' then
  begin
    Machine := ExeMachine(HexChatExe);
    Log('HexChat found : ' + HexChatExe + ' (' + Machine + ')');
    if Machine = 'x86' then
    begin
      Log('32-bit HexChat : not supported');
      HexChatExe := '';
      if not WizardSilent then
        MsgBox('The HexChat installed here is the 32-bit version, which CWirc ' +
          'doesn''t support : install the 64-bit HexChat to use CWirc with it.',
          mbInformation, MB_OK);
    end;
  end;

  MircExe := FindClient('mIRC', 'mIRC', 'mirc.exe');
  if MircExe <> '' then
  begin
    MircMachine := ExeMachine(MircExe);
    MircDir := FindMircDir(MircExe);
    Log('mIRC found : ' + MircExe + ' (' + MircMachine + '), settings in ' + MircDir);
#ifndef Mirc32Dir
    if MircMachine = 'x86' then
    begin
      Log('This setup has no 32-bit mIRC files');
      MircExe := '';
    end;
#endif
  end;

  if (HexChatExe = '') and (MircExe = '') then
  begin
    SuppressibleMsgBox('No IRC client CWirc works with was found.' + #13#10#13#10 +
      'CWirc is a plugin for HexChat (64-bit, https://hexchat.github.io) and ' +
      'mIRC (https://www.mirc.com) : install one of them first, then run ' +
      'this setup again.', mbError, MB_OK, IDOK);
    Result := False;
  end;
end;

procedure InitializeWizard;
begin
  ClientsPage := CreateInputOptionPage(wpLicense, 'IRC clients',
    'Which IRC clients should CWirc be installed for ?',
    'CWirc found these IRC clients. Pick the ones to install it for, then ' +
    'click Next.', False, False);
  HexChatIndex := -1;
  MircIndex := -1;
  if HexChatExe <> '' then
    HexChatIndex := ClientsPage.Add('HexChat  (' + HexChatExe + ')');
  if MircExe <> '' then
    MircIndex := ClientsPage.Add('mIRC  (' + MircExe + ')');
  if HexChatIndex >= 0 then ClientsPage.Values[HexChatIndex] := True;
  if MircIndex >= 0 then ClientsPage.Values[MircIndex] := True;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID = ClientsPage.ID then
  begin
    if not WantHexChat and not WantMirc then
    begin
      MsgBox('Pick at least one IRC client.', mbError, MB_OK);
      Result := False;
      Exit;
    end;
    Result := WaitForClose('cwirc_frontend.exe', 'The CWirc control panel');
    if Result and WantHexChat then
      Result := WaitForClose('hexchat.exe', 'HexChat');
    if Result and WantMirc then
      Result := WaitForClose('mirc.exe', 'mIRC');
  end;
end;

{ A silent setup skips the clients page (and NextButtonClick) : check here,
  which every setup goes through. }
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if not (WaitForClose('cwirc_frontend.exe', 'The CWirc control panel') and
      (not WantHexChat or WaitForClose('hexchat.exe', 'HexChat')) and
      (not WantMirc or WaitForClose('mirc.exe', 'mIRC'))) then
    Result := 'Close the IRC clients and the CWirc control panel, then run the setup again.';
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    if WantMirc then
    begin
      AddMircScript(MircDir + '\mirc.ini');
      { Where the uninstaller finds it }
      ForceDirectories(ExpandConstant('{userappdata}\CWirc\uninstall'));
      SaveStringToFile(ExpandConstant('{userappdata}\CWirc\uninstall\mircdir.txt'),
        MircDir, False);
    end;
  end;
end;

{ ---- Uninstall ---- }

function InitializeUninstall: Boolean;
begin
  Result := WaitForClose('cwirc_frontend.exe', 'The CWirc control panel') and
    WaitForClose('hexchat.exe', 'HexChat') and WaitForClose('mirc.exe', 'mIRC');
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Dir: AnsiString;
begin
  { Before the files go : take the script out of mirc.ini }
  if CurUninstallStep = usUninstall then
    if LoadStringFromFile(ExpandConstant('{userappdata}\CWirc\uninstall\mircdir.txt'), Dir) then
    begin
      UninstallMircDir := Trim(Dir);
      RemoveMircScript(UninstallMircDir + '\mirc.ini');
      DeleteFile(ExpandConstant('{userappdata}\CWirc\uninstall\mircdir.txt'));
    end;

  { After : the folders, if empty }
  if CurUninstallStep = usPostUninstall then
  begin
    if UninstallMircDir <> '' then
    begin
      RemoveDir(UninstallMircDir + '\cwirc\extensions');
      RemoveDir(UninstallMircDir + '\cwirc\doc');
      RemoveDir(UninstallMircDir + '\cwirc');
    end;
    RemoveDir(ExpandConstant('{userappdata}\CWirc\uninstall'));
  end;
end;
