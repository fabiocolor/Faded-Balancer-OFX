; FadedBalancer Pro - Inno Setup script (unsigned): Install or Uninstall in one .exe
; Build after compiling: run build_unified.ps1 first, then compile with iscc FadedBalancerPro.iss
; Bundle expected at: ..\..\build_unified\FadedBalancerPro.ofx.bundle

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
WizardStyle=modern
InfoBeforeFile=InstallNote.txt

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
WelcomeLabel2=Choose to install or uninstall [name].%n%nIf Windows SmartScreen appears, choose "More info" then "Run anyway" — this is normal for unsigned software.

[Files]
; System-wide OFX path
Source: "..\..\build_unified\FadedBalancerPro.ofx.bundle\*"; DestDir: "{commoncf}\OFX\Plugins\FadedBalancerPro.ofx.bundle"; Flags: ignoreversion recursesubdirs createallsubdirs; Check: not IsUninstallSelected

[Code]
var
  OptionsPage: TInputOptionWizardPage;

function IsUninstallSelected: Boolean;
begin
  Result := (OptionsPage <> nil) and (OptionsPage.SelectedValueIndex = 1);
end;

procedure InitializeWizard;
begin
  OptionsPage := CreateInputOptionPage(wpWelcome,
    'Install or Uninstall',
    'Choose what you want to do',
    'Select one option, then click Next.',
    True, False);
  OptionsPage.Add('Install Faded Balancer Pro (for use in DaVinci Resolve and other OFX hosts)');
  OptionsPage.Add('Uninstall Faded Balancer Pro (remove the plugin from this computer)');
  OptionsPage.Values[0] := True;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
begin
  if (CurStep = ssPostInstall) and IsUninstallSelected then begin
    Exec('cmd.exe', '/c rd /s /q "{commoncf}\OFX\Plugins\FadedBalancerPro.ofx.bundle"', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  end;
end;
