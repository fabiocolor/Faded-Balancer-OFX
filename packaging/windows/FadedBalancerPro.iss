; FadedBalancer Pro - Standard installer
; Build after compiling: run build_unified.ps1 first, then compile with iscc FadedBalancerPro.iss
; Bundle expected at: ..\..\build_unified\FadedBalancerPro.ofx.bundle

#define MyAppName "FadedBalancer Pro"
#ifndef MyAppVersion
#define MyAppVersion "1.10.0"
#endif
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
DefaultDirName={commoncf}\OFX\Plugins
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
DisableDirPage=yes
OutputDir=output
OutputBaseFilename=FadedBalancerPro-{#MyAppVersion}-win64
SetupIconFile=
Compression=lzma2
SolidCompression=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
CloseApplications=yes
WizardStyle=modern
InfoBeforeFile=InstallNote.txt
UninstallDisplayIcon={app}\FadedBalancerPro.ofx.bundle\Contents\Win64\FadedBalancerPro.ofx
ChangesAssociations=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
; System-wide OFX path
Source: "..\..\build_unified\FadedBalancerPro.ofx.bundle\*"; DestDir: "{commoncf}\OFX\Plugins\FadedBalancerPro.ofx.bundle"; Flags: ignoreversion recursesubdirs createallsubdirs

[Code]
procedure CurStepChanged(CurStep: TSetupStep);
var
  BundlePath: string;
begin
  if CurStep = ssInstall then
  begin
    // Always remove any older bundle before unpacking so upgrades over v1.7/v1.8
    // do not leave stale sidecar kernels or outdated metadata files behind.
    BundlePath := ExpandConstant('{commoncf}\OFX\Plugins\FadedBalancerPro.ofx.bundle');
    if DirExists(BundlePath) then
      DelTree(BundlePath, True, True, True);
  end;
end;
