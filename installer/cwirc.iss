; CWirc for HexChat - Windows installer (Inno Setup 6)
;
; Installs the plugin into the current user's HexChat addons folder :
;   %APPDATA%\HexChat\addons\cwirc.dll
;   %APPDATA%\HexChat\addons\cwirc\cwirc_frontend.exe
;   %APPDATA%\HexChat\addons\cwirc\extensions\cw_practice.exe
; after checking that (64-bit) HexChat is installed and not running.
; No administrator rights needed. Uninstalling leaves the settings
; (%APPDATA%\CWirc) alone.
;
; Built by the CMake "installer" target, or by hand from an install tree :
;   cmake --install build --prefix dist
;   ISCC /DDistDir=dist /DSrcDir=. /DAppVersion=2.0.0 installer\cwirc.iss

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
AppName=CWirc for HexChat
AppVersion={#AppVersion}
AppVerName=CWirc {#AppVersion} for HexChat
AppPublisher=CWirc
DefaultDirName={userappdata}\HexChat\addons
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes
UsePreviousAppDir=no
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallFilesDir={app}\cwirc\uninstall
UninstallDisplayName=CWirc {#AppVersion} for HexChat
OutputDir={#OutDir}
OutputBaseFilename=CWirc-{#AppVersion}-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
LicenseFile={#SrcDir}\COPYING
CloseApplications=no

[Files]
Source: "{#DistDir}\addons\cwirc.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\addons\cwirc\cwirc_frontend.exe"; DestDir: "{app}\cwirc"; Flags: ignoreversion
Source: "{#DistDir}\addons\cwirc\extensions\cw_practice.exe"; DestDir: "{app}\cwirc\extensions"; Flags: ignoreversion
Source: "{#SrcDir}\README.windows"; DestDir: "{app}\cwirc\doc"; DestName: "README-windows.txt"; Flags: ignoreversion
Source: "{#SrcDir}\README.usbkey"; DestDir: "{app}\cwirc\doc"; DestName: "README-usbkey.txt"; Flags: ignoreversion
Source: "{#SrcDir}\COPYING"; DestDir: "{app}\cwirc\doc"; DestName: "COPYING.txt"; Flags: ignoreversion

[UninstallDelete]
; Folders the plugin leaves behind, if empty
Type: dirifempty; Name: "{app}\cwirc\extensions"
Type: dirifempty; Name: "{app}\cwirc\doc"
Type: dirifempty; Name: "{app}\cwirc"

[Messages]
FinishedLabelNoIcons=CWirc is installed.%n%nStart HexChat, join a channel and type /CW to open the CWirc control panel.%n%nThe notes are in %APPDATA%\HexChat\addons\cwirc\doc.

[Code]
const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall';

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

{ hexchat.exe in a folder, if it's there }
function ExeIn(Dir: String): String;
begin
  Result := '';
  if (Dir <> '') and FileExists(AddBackslash(RemoveQuotes(Dir)) + 'hexchat.exe') then
    Result := AddBackslash(RemoveQuotes(Dir)) + 'hexchat.exe';
end;

{ Look through one uninstall key for HexChat's entry }
function FromUninstall(Root: Integer): String;
var
  Names: TArrayOfString;
  I: Integer;
  Name, Loc: String;
begin
  Result := '';
  if not RegGetSubkeyNames(Root, UninstallKey, Names) then
    Exit;
  for I := 0 to GetArrayLength(Names) - 1 do
    if RegQueryStringValue(Root, UninstallKey + '\' + Names[I], 'DisplayName', Name) and
       (Pos('hexchat', Lowercase(Name)) = 1) and
       RegQueryStringValue(Root, UninstallKey + '\' + Names[I], 'InstallLocation', Loc) then
    begin
      Result := ExeIn(Loc);
      if Result <> '' then
        Exit;
    end;
end;

{ Where's hexchat.exe ? '' if HexChat doesn't seem to be installed }
function FindHexChat: String;
var
  S: String;
begin
  Result := FromUninstall(HKLM64);
  if Result = '' then Result := FromUninstall(HKCU);
  if Result = '' then Result := FromUninstall(HKLM32);
  if (Result = '') and RegQueryStringValue(HKLM64,
      'Software\Microsoft\Windows\CurrentVersion\App Paths\hexchat.exe', '', S) and
      FileExists(RemoveQuotes(S)) then
    Result := RemoveQuotes(S);
  if Result = '' then Result := ExeIn(ExpandConstant('{commonpf64}\HexChat'));
  if Result = '' then Result := ExeIn(ExpandConstant('{localappdata}\Programs\HexChat'));
  if Result = '' then Result := ExeIn(ExpandConstant('{commonpf32}\HexChat'));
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

{ The files can't be replaced while HexChat (or CWirc's panel) runs : ask
  for it to be closed. A silent setup gives up instead (the message box
  would answer itself). }
function WaitForHexChatToClose: Boolean;
begin
  Result := True;
  while IsRunning('hexchat.exe') or IsRunning('cwirc_frontend.exe') do
  begin
    if WizardSilent then
    begin
      Log('HexChat is running : close it and run the setup again');
      SuppressibleMsgBox('HexChat is running : close it and run the setup again.',
        mbError, MB_OK, IDOK);
      Result := False;
      Exit;
    end;
    if MsgBox('HexChat is running. Please close it, then click OK.',
        mbInformation, MB_OKCANCEL) = IDCANCEL then
    begin
      Result := False;
      Exit;
    end;
  end;
end;

function InitializeSetup: Boolean;
var
  Exe, Machine: String;
begin
  Result := True;

  { HexChat installed, and the 64-bit build ? }
  Exe := FindHexChat;
  if Exe = '' then
  begin
    Result := MsgBox('HexChat doesn''t seem to be installed.' + #13#10#13#10 +
      'CWirc is a HexChat plugin : install HexChat first (the 64-bit version, ' +
      'from https://hexchat.github.io), then run this setup again.' + #13#10#13#10 +
      'Install CWirc anyway ?', mbError, MB_YESNO or MB_DEFBUTTON2) = IDYES;
    if not Result then
      Exit;
  end
  else
  begin
    Machine := ExeMachine(Exe);
    if Machine = 'x86' then
    begin
      MsgBox('The HexChat installed here (' + Exe + ') is the 32-bit version.' + #13#10#13#10 +
        'CWirc needs 64-bit HexChat : install the 64-bit ' +
        'version from https://hexchat.github.io, then run this setup again.',
        mbError, MB_OK);
      Result := False;
      Exit;
    end;
    Log('HexChat found : ' + Exe + ' (' + Machine + ')');
  end;

  if not WaitForHexChatToClose then
    Result := False;
end;

function InitializeUninstall: Boolean;
begin
  Result := True;
  if not WaitForHexChatToClose then
    Result := False;
end;
