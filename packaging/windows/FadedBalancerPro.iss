; FadedBalancer Pro - Inno Setup script (unsigned installer)
; Build after compiling: run build_unified.ps1 first, then compile this script with iscc FadedBalancerPro.iss
; Bundle is expected at: ..\..\build_unified\FadedBalancerPro.ofx.bundle

#define MyAppName "FadedBalancer Pro"
#define MyAppVersion "1.6.0"
#define MyAppPublisher "fabiocolor"
#define MyAppURL "https://github.com/fabiocolor/Faded-Balancer-OFX"

[Setup]
AppId={{A1B2C3D4-E5F6-7890-ABCD-EF1234567890}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}/releases
DefaultDirName={cf}\OFX\Plugins
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
; Fixed install path - OFX standard location
DisableDirPage=yes
OutputDir=output
OutputBaseFilename=FadedBalancerPro-{#MyAppVersion}-win64
SetupIconFile=
Compression=lzma2
SolidCompression=yes
PrivilegesRequired=admin
; Unsigned
SignTool=
WizardStyle=modern
; First-run note for SmartScreen
InfoBeforeFile=InstallNote.txt

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
WelcomeLabel2=This will install [name] for use in DaVinci Resolve and other OFX hosts.%n%nIf Windows SmartScreen appears, choose "More info" then "Run anyway" — this is normal for unsigned software.

[Files]
; Bundle lives at repo/build_unified/FadedBalancerPro.ofx.bundle (Contents/Win64 + .cl etc.)
Source: "..\..\build_unified\FadedBalancerPro.ofx.bundle\*"; DestDir: "{app}\FadedBalancerPro.ofx.bundle"; Flags: ignoreversion recursesubdirs createallsubdirs

[Run]
; Optional: open OFX folder so user can confirm
; Filename: "explorer"; Parameters: "{app}"; Description: "Open plugins folder"; Flags: postinstall nowait skipifsilent

[Code]
function InitializeSetup(): Boolean;
begin
  Result := True;
end;
