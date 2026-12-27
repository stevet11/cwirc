; CWirc - Windows installer (Inno Setup 6)
; (c) Steve Thielemann KX4XD - 2026
;
; Installs CWirc for the IRC clients it finds, for the current user :
;   HexChat (64-bit) : %APPDATA%\HexChat\addons\cwirc.dll
;                      %APPDATA%\HexChat\addons\cwirc\  (control panel, extensions)
;   mIRC             : <mIRC settings folder>\cwirc\  (cwirc.dll, cwirc.mrc, control
;                      panel, extensions), and cwirc.mrc in mirc.ini's scripts
;   AdiIRC           : %LOCALAPPDATA%\AdiIRC\cwirc\  (the mIRC files), and
;                      cwirc.mrc in AdiIRC's config.ini [Scripts]
; The mIRC files match the client's own build (32 or 64-bit : AdiIRC, a .NET
; program, runs 64-bit on 64-bit Windows). The clients must be
; closed while installing. No administrator rights needed. Uninstalling leaves
; the settings (%APPDATA%\CWirc) alone.
;
; Built by the CMake "installer" target, or by hand from install trees :
;   ISCC /DAppVersion=2.2.0 /DSrcDir=. /DDistDir=dist [/DMirc32Dir=dist-x86\mirc]
;        installer\cwirc.iss
; DistDir is a 64-bit install tree (addons\ and mirc\) ; Mirc32Dir is the mirc\
; folder of a 32-bit one, for 32-bit mIRC.

#ifndef AppVersion
  #define AppVersion "2.2.0"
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
Source: "{#SrcDir}\MANUAL"; DestDir: "{code:HexChatAddons}\cwirc\doc"; DestName: "MANUAL.txt"; Check: WantHexChat; Flags: ignoreversion
Source: "{#SrcDir}\README.windows"; DestDir: "{code:HexChatAddons}\cwirc\doc"; DestName: "README-windows.txt"; Check: WantHexChat; Flags: ignoreversion
Source: "{#SrcDir}\README.usbkey"; DestDir: "{code:HexChatAddons}\cwirc\doc"; DestName: "README-usbkey.txt"; Check: WantHexChat; Flags: ignoreversion
Source: "{#SrcDir}\COPYING"; DestDir: "{code:HexChatAddons}\cwirc\doc"; DestName: "COPYING.txt"; Check: WantHexChat; Flags: ignoreversion

; mIRC, 64-bit build
Source: "{#DistDir}\mirc\*"; DestDir: "{code:MircCwirc}"; Check: WantMirc64; Flags: ignoreversion recursesubdirs
#ifdef Mirc32Dir
; mIRC, 32-bit build
Source: "{#Mirc32Dir}\*"; DestDir: "{code:MircCwirc}"; Check: WantMirc32; Flags: ignoreversion recursesubdirs
#endif
Source: "{#SrcDir}\MANUAL"; DestDir: "{code:MircCwirc}\doc"; DestName: "MANUAL.txt"; Check: WantMirc; Flags: ignoreversion
Source: "{#SrcDir}\README.windows"; DestDir: "{code:MircCwirc}\doc"; DestName: "README-windows.txt"; Check: WantMirc; Flags: ignoreversion
Source: "{#SrcDir}\README.usbkey"; DestDir: "{code:MircCwirc}\doc"; DestName: "README-usbkey.txt"; Check: WantMirc; Flags: ignoreversion
Source: "{#SrcDir}\COPYING"; DestDir: "{code:MircCwirc}\doc"; DestName: "COPYING.txt"; Check: WantMirc; Flags: ignoreversion

; AdiIRC : the mIRC files
Source: "{#DistDir}\mirc\*"; DestDir: "{code:AdiCwirc}"; Check: WantAdi64; Flags: ignoreversion recursesubdirs
#ifdef Mirc32Dir
Source: "{#Mirc32Dir}\*"; DestDir: "{code:AdiCwirc}"; Check: WantAdi32; Flags: ignoreversion recursesubdirs
#endif
Source: "{#SrcDir}\MANUAL"; DestDir: "{code:AdiCwirc}\doc"; DestName: "MANUAL.txt"; Check: WantAdi; Flags: ignoreversion
Source: "{#SrcDir}\README.windows"; DestDir: "{code:AdiCwirc}\doc"; DestName: "README-windows.txt"; Check: WantAdi; Flags: ignoreversion
Source: "{#SrcDir}\README.usbkey"; DestDir: "{code:AdiCwirc}\doc"; DestName: "README-usbkey.txt"; Check: WantAdi; Flags: ignoreversion
Source: "{#SrcDir}\COPYING"; DestDir: "{code:AdiCwirc}\doc"; DestName: "COPYING.txt"; Check: WantAdi; Flags: ignoreversion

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
  AdiScript = '.\cwirc\cwirc.mrc';

type
  TAnsiLines = array of AnsiString;	{ .ini lines, as bytes }

var
  HexChatExe, MircExe, MircMachine, MircDir, UninstallMircDir: String;
  AdiExe, AdiMachine, AdiDir, UninstallAdiDir: String;
  ClientsPage: TInputOptionWizardPage;
  HexChatIndex, MircIndex, AdiIndex: Integer;

{ ---- Finding the clients ---- }

{ Little-endian numbers in a file's bytes, at 0-based offsets (-1 past the end) }
function U16(const Data: AnsiString; Off: Integer): Integer;
begin
  Result := -1;
  if (Off >= 0) and (Off + 2 <= Length(Data)) then
    Result := Ord(Data[Off + 1]) + Ord(Data[Off + 2]) * 256;
end;

function U32(const Data: AnsiString; Off: Integer): Integer;
begin
  Result := -1;
  if (Off >= 0) and (Off + 4 <= Length(Data)) and (Ord(Data[Off + 4]) < $80) then
    Result := U16(Data, Off) + U16(Data, Off + 2) * 65536;
end;

{ A .NET program's CLR flags (-1 for a native one) }
function ClrFlags(const Data: AnsiString; PE: Integer): Integer;
var
  Opt, Dirs, Rva, NSec, S, I, VA: Integer;
begin
  Result := -1;
  Opt := PE + 24;
  if U16(Data, Opt) = $20B then
    Dirs := Opt + 112	{ PE32+ }
  else
    Dirs := Opt + 96;
  Rva := U32(Data, Dirs + 14 * 8);	{ the CLR header }
  if Rva <= 0 then
    Exit;
  NSec := U16(Data, PE + 6);
  S := Opt + U16(Data, PE + 20);
  for I := 0 to NSec - 1 do
  begin
    VA := U32(Data, S + 12);
    if (VA >= 0) and (Rva >= VA) and (Rva < VA + U32(Data, S + 8)) then
    begin
      Result := U32(Data, Rva - VA + U32(Data, S + 20) + 16);
      Exit;
    end;
    S := S + 40;
  end;
end;

{ The CPU a program runs as, from its PE header : 'x64', 'x86' or ''. A .NET
  program built for any CPU (AdiIRC) runs 64-bit : this setup is 64-bit only }
function ExeMachine(Path: String): String;
var
  Data: AnsiString;
  PE, Machine, Flags: Integer;
begin
  Result := '';
  if not LoadStringFromFile(Path, Data) or (Length(Data) < $40) then
    Exit;
  PE := U32(Data, $3C);
  Machine := U16(Data, PE + 4);
  if Machine = $8664 then
    Result := 'x64'
  else if Machine = $14C then
  begin
    Result := 'x86';
    { ILONLY, without 32BITREQUIRED / 32BITPREFERRED }
    Flags := ClrFlags(Data, PE);
    if (Flags > 0) and ((Flags and 1) <> 0) and ((Flags and $20002) = 0) then
      Result := 'x64';
  end;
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
  Display, Loc, Key: String;
begin
  Result := '';
  if not RegGetSubkeyNames(Root, UninstallKey, Names) then
    Exit;
  for I := 0 to GetArrayLength(Names) - 1 do
  begin
    Key := UninstallKey + '\' + Names[I];
    if RegQueryStringValue(Root, Key, 'DisplayName', Display) and
       (Pos(Lowercase(Name), Lowercase(Display)) = 1) then
    begin
      if RegQueryStringValue(Root, Key, 'InstallLocation', Loc) then
        Result := ExeIn(Loc, Exe);
      { Some (AdiIRC) leave InstallLocation empty : "<exe>,0" in DisplayIcon }
      if (Result = '') and RegQueryStringValue(Root, Key, 'DisplayIcon', Loc) then
      begin
        if Pos(',', Loc) > 0 then
          Loc := Copy(Loc, 1, Pos(',', Loc) - 1);
        Result := ExeIn(ExtractFilePath(RemoveQuotes(Loc)), Exe);
      end;
      if Result <> '' then
        Exit;
    end;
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

{ AdiIRC keeps its settings and scripts in %LOCALAPPDATA%\AdiIRC, or next to
  AdiIRC.exe for a portable copy (outside Program Files, whose config.ini is
  only the defaults) }
function FindAdiDir(Exe: String): String;
var
  ExeDir: String;
begin
  Result := ExpandConstant('{localappdata}\AdiIRC');
  ExeDir := RemoveBackslash(ExtractFilePath(Exe));
  if not FileExists(Result + '\config.ini') and FileExists(ExeDir + '\config.ini') and
     (Pos(Lowercase(ExpandConstant('{commonpf64}')), Lowercase(ExeDir)) <> 1) and
     (Pos(Lowercase(ExpandConstant('{commonpf32}')), Lowercase(ExeDir)) <> 1) then
    Result := ExeDir;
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

function WantAdi: Boolean;
begin
  Result := (AdiIndex >= 0) and ClientsPage.Values[AdiIndex];
end;

function WantAdi64: Boolean;
begin
  Result := WantAdi and (AdiMachine = 'x64');
end;

function WantAdi32: Boolean;
begin
  Result := WantAdi and (AdiMachine = 'x86');
end;

function AdiCwirc(Param: String): String;
begin
  Result := AdiDir + '\cwirc';
end;

function HexChatAddons(Param: String): String;
begin
  Result := ExpandConstant('{userappdata}\HexChat\addons');
end;

function MircCwirc(Param: String): String;
begin
  Result := MircDir + '\cwirc';
end;

{ ---- The scripts the clients load : mirc.ini's [rfiles] section, AdiIRC's
  config.ini [Scripts], as n0=..., n1=... The files are edited as bytes, to
  keep whatever else is in them as it is. ---- }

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
function IsOurScript(Line, Script: String): Boolean;
var
  P: Integer;
begin
  P := Pos('=', Line);
  Result := (P > 1) and (Lowercase(Line[1]) = 'n') and
    (CompareText(Trim(Copy(Line, P + 1, Length(Line))), Script) = 0);
end;

{ Add the script to an .ini's section, unless it's there already }
procedure AddScript(Ini, SectionName, Script: String);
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
      if CompareText(Line, SectionName) = 0 then
      begin
        Section := I;
        Last := I;
      end;
    end
    else if Section >= 0 then
    begin
      if IsOurScript(Line, Script) then
      begin
        Log(Ini + ' already loads ' + Script);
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
    { No such section yet : add it at the end }
    SetArrayLength(Lines, N + 2);
    Lines[N] := SectionName;
    Lines[N + 1] := 'n0=' + Script;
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
        Kept[J] := 'n' + IntToStr(Highest + 1) + '=' + Script;
        J := J + 1;
      end;
    end;
    Lines := Kept;
  end;

  ForceDirectories(ExtractFilePath(Ini));
  if SaveStringToFile(Ini, JoinLines(Lines), False) then
    Log('Added ' + Script + ' to ' + Ini)
  else
    Log('Could not write ' + Ini);
end;

{ Take the script out of an .ini }
procedure RemoveScript(Ini, Script: String);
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
    if IsOurScript(Trim(Lines[I]), Script) then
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

  AdiExe := FindClient('AdiIRC', 'AdiIRC', 'AdiIRC.exe');
  if AdiExe <> '' then
  begin
    AdiMachine := ExeMachine(AdiExe);
    AdiDir := FindAdiDir(AdiExe);
    Log('AdiIRC found : ' + AdiExe + ' (runs ' + AdiMachine + '), settings in ' + AdiDir);
#ifndef Mirc32Dir
    if AdiMachine = 'x86' then
    begin
      Log('This setup has no 32-bit files for AdiIRC');
      AdiExe := '';
    end;
#endif
  end;

  if (HexChatExe = '') and (MircExe = '') and (AdiExe = '') then
  begin
    SuppressibleMsgBox('No IRC client CWirc works with was found.' + #13#10#13#10 +
      'CWirc is a plugin for HexChat (64-bit, https://hexchat.github.io), ' +
      'mIRC (https://www.mirc.com) and AdiIRC (https://adiirc.com) : install ' +
      'one of them first, then run this setup again.', mbError, MB_OK, IDOK);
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
  AdiIndex := -1;
  if HexChatExe <> '' then
    HexChatIndex := ClientsPage.Add('HexChat  (' + HexChatExe + ')');
  if MircExe <> '' then
    MircIndex := ClientsPage.Add('mIRC  (' + MircExe + ')');
  if AdiExe <> '' then
    AdiIndex := ClientsPage.Add('AdiIRC  (' + AdiExe + ')');
  if HexChatIndex >= 0 then ClientsPage.Values[HexChatIndex] := True;
  if MircIndex >= 0 then ClientsPage.Values[MircIndex] := True;
  if AdiIndex >= 0 then ClientsPage.Values[AdiIndex] := True;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID = ClientsPage.ID then
  begin
    if not WantHexChat and not WantMirc and not WantAdi then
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
    if Result and WantAdi then
      Result := WaitForClose('AdiIRC.exe', 'AdiIRC');
  end;
end;

{ A silent setup skips the clients page (and NextButtonClick) : check here,
  which every setup goes through. }
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if not (WaitForClose('cwirc_frontend.exe', 'The CWirc control panel') and
      (not WantHexChat or WaitForClose('hexchat.exe', 'HexChat')) and
      (not WantMirc or WaitForClose('mirc.exe', 'mIRC')) and
      (not WantAdi or WaitForClose('AdiIRC.exe', 'AdiIRC'))) then
    Result := 'Close the IRC clients and the CWirc control panel, then run the setup again.';
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    if WantMirc then
    begin
      AddScript(MircDir + '\mirc.ini', '[rfiles]', MircScript);
      { Where the uninstaller finds it }
      ForceDirectories(ExpandConstant('{userappdata}\CWirc\uninstall'));
      SaveStringToFile(ExpandConstant('{userappdata}\CWirc\uninstall\mircdir.txt'),
        MircDir, False);
    end;
    if WantAdi then
    begin
      { A config.ini of our own would look like AdiIRC had been set up :
        without one (AdiIRC never started), the script is loaded by hand }
      if FileExists(AdiDir + '\config.ini') then
        AddScript(AdiDir + '\config.ini', '[Scripts]', AdiScript)
      else
      begin
        Log('No ' + AdiDir + '\config.ini : AdiIRC never started');
        if not WizardSilent then
          MsgBox('AdiIRC hasn''t been started yet : start it, then type' + #13#10#13#10 +
            '/load -rs ' + AdiDir + '\cwirc\cwirc.mrc' + #13#10#13#10 +
            'to load CWirc.', mbInformation, MB_OK);
      end;
      ForceDirectories(ExpandConstant('{userappdata}\CWirc\uninstall'));
      SaveStringToFile(ExpandConstant('{userappdata}\CWirc\uninstall\adiircdir.txt'),
        AdiDir, False);
    end;
  end;
end;

{ ---- Uninstall ---- }

function InitializeUninstall: Boolean;
begin
  Result := WaitForClose('cwirc_frontend.exe', 'The CWirc control panel') and
    WaitForClose('hexchat.exe', 'HexChat') and WaitForClose('mirc.exe', 'mIRC') and
    WaitForClose('AdiIRC.exe', 'AdiIRC');
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Dir: AnsiString;
begin
  { Before the files go : take the script out of mirc.ini, AdiIRC's config.ini }
  if CurUninstallStep = usUninstall then
  begin
    if LoadStringFromFile(ExpandConstant('{userappdata}\CWirc\uninstall\mircdir.txt'), Dir) then
    begin
      UninstallMircDir := Trim(Dir);
      RemoveScript(UninstallMircDir + '\mirc.ini', MircScript);
      DeleteFile(ExpandConstant('{userappdata}\CWirc\uninstall\mircdir.txt'));
    end;
    if LoadStringFromFile(ExpandConstant('{userappdata}\CWirc\uninstall\adiircdir.txt'), Dir) then
    begin
      UninstallAdiDir := Trim(Dir);
      RemoveScript(UninstallAdiDir + '\config.ini', AdiScript);
      DeleteFile(ExpandConstant('{userappdata}\CWirc\uninstall\adiircdir.txt'));
    end;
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
    if UninstallAdiDir <> '' then
    begin
      RemoveDir(UninstallAdiDir + '\cwirc\extensions');
      RemoveDir(UninstallAdiDir + '\cwirc\doc');
      RemoveDir(UninstallAdiDir + '\cwirc');
    end;
    RemoveDir(ExpandConstant('{userappdata}\CWirc\uninstall'));
  end;
end;
