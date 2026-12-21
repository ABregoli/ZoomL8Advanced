; ZOOM L-8 ADVANCED - installer per Windows 10/11 a 64 bit (Inno Setup 6.3+).
; Non si compila da solo: usare packaging\windows\crea-pacchetto.ps1, che
; prepara la cartella dei file (StageDir) e passa versione e percorsi.
#ifndef AppVersion
  #error Usa packaging\windows\crea-pacchetto.ps1
#endif

[Setup]
; Non cambiare AppId: serve a riconoscere le versioni già installate.
AppId={{7E0B5C52-3B0E-4C0B-9C7D-5A1E8A1F0C38}
AppName=ZOOM L-8 Advanced
AppVersion={#AppVersion}
AppVerName=ZOOM L-8 Advanced {#AppVersion}
VersionInfoVersion={#AppVersion}
DefaultDirName={autopf}\ZoomL8Advanced
DisableProgramGroupPage=yes
DisableDirPage=no
; Di serie per il solo utente (senza password di amministratore); una domanda
; iniziale permette di installare per tutti gli utenti.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir={#OutDir}
OutputBaseFilename=ZoomL8Advanced-{#AppVersion}-windows-x64-setup
SetupIconFile=zoom-l8-advanced.ico
UninstallDisplayIcon={app}\ZoomL8Advanced.exe
UninstallDisplayName=ZOOM L-8 Advanced
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "it"; MessagesFile: "compiler:Languages\Italian.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
it.OpenManual=Manuale delle procedure
en.OpenManual=User manual (Italian)
it.Diagnostics=Diagnostica dello Zoom L-8
en.Diagnostics=Zoom L-8 diagnostics
it.GetDriver=Apri la pagina Zoom per scaricare il driver ZOOM L-8 (non trovato su questo PC: serve per usare il mixer)
en.GetDriver=Open the Zoom page to download the ZOOM L-8 driver (not found on this PC: required to use the mixer)

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\ZOOM L-8 Advanced\ZOOM L-8 Advanced"; Filename: "{app}\ZoomL8Advanced.exe"; WorkingDir: "{app}"
Name: "{autoprograms}\ZOOM L-8 Advanced\{cm:OpenManual}"; Filename: "{app}\doc\MANUALE_PROCEDURE.md"
; Finestra che resta aperta; il rapporto va nella cartella dell'utente.
Name: "{autoprograms}\ZOOM L-8 Advanced\{cm:Diagnostics}"; Filename: "{cmd}"; Parameters: "/k """"{app}\zl8_diag.exe"" --list"""; WorkingDir: "%USERPROFILE%"
Name: "{autodesktop}\ZOOM L-8 Advanced"; Filename: "{app}\ZoomL8Advanced.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "https://zoomcorp.com/it/it/digital-mixer-multi-track-recorders/digital-mixer-recorder/LIVETRAK-L-8/l-8-support/"; Description: "{cm:GetDriver}"; Flags: shellexec nowait postinstall skipifsilent; Check: DriverMissing
Filename: "{app}\ZoomL8Advanced.exe"; Description: "{cm:LaunchProgram,ZOOM L-8 Advanced}"; Flags: nowait postinstall skipifsilent

; Disinstallazione: impostazioni, profili, scalette e registrazioni in
; %APPDATA%\ZoomL8Advanced NON vengono toccati.

[Code]
// I driver ASIO si registrano in HKLM\SOFTWARE\ASIO\<nome>.
function DriverMissing: Boolean;
var
  Names: TArrayOfString;
  I: Integer;
begin
  Result := True;
  if RegGetSubkeyNames(HKLM64, 'SOFTWARE\ASIO', Names) then
    for I := 0 to GetArrayLength(Names) - 1 do
      if (Pos('L-8', Uppercase(Names[I])) > 0) or (Pos('L8', Uppercase(Names[I])) > 0) then
        Result := False;
end;
