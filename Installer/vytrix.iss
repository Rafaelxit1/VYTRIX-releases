#ifndef AppVersion
  #define AppVersion "0.2.0"
#endif

#define AppName "VYTRIX Optimizer"
#define AppPublisher "VYTRIX"
#define AppExeName "VYTRIX.exe"
#define AppServiceName "VYTRIXService"

[Setup]
AppId={{B1E3B93A-9C57-4D0A-AE45-8D4C7F5E53D2}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={autopf}\VYTRIX
DefaultGroupName=VYTRIX
DisableProgramGroupPage=yes
UsePreviousAppDir=yes
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\VYTRIX.exe
SetupIconFile=..\Assets\Icons\vytrix.ico
OutputDir=..\Dist\Release
OutputBaseFilename=VYTRIX-Setup-{#AppVersion}-x64
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
CloseApplications=yes
RestartApplications=no
SetupLogging=yes
UninstallLogging=yes
VersionInfoCompany={#AppPublisher}
VersionInfoDescription={#AppName} Setup
VersionInfoProductName={#AppName}
VersionInfoProductVersion={#AppVersion}.0
VersionInfoVersion={#AppVersion}.0

#ifdef VYTRIX_SIGNED
SignTool=VYTRIXSign
SignedUninstaller=yes
#endif

[Languages]
Name: "portuguese"; MessagesFile: "compiler:Languages\Portuguese.isl"

[Tasks]
Name: "desktopicon"; Description: "Criar atalho no Ambiente de Trabalho"; GroupDescription: "Atalhos:"; Flags: unchecked
Name: "service"; Description: "Instalar e iniciar o serviço privilegiado VYTRIX (recomendado)"; GroupDescription: "Componentes:"; Flags: checkedonce

[Files]
Source: "..\Dist\VYTRIX\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: "*.pdb"

[Icons]
Name: "{group}\VYTRIX Optimizer"; Filename: "{app}\VYTRIX.exe"; WorkingDir: "{app}"
Name: "{autodesktop}\VYTRIX Optimizer"; Filename: "{app}\VYTRIX.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\VYTRIX.exe"; Description: "Abrir VYTRIX Optimizer"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent

[Code]
var
  GServiceWasInstalled: Boolean;
  GServiceStoppedForUpgrade: Boolean;
  GServiceRestartedAfterUpgrade: Boolean;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ResultCode: Integer;
  ServiceExe: String;
begin
  Result := '';
  GServiceWasInstalled := RegKeyExists(HKLM, 'SYSTEM\CurrentControlSet\Services\{#AppServiceName}');
  GServiceStoppedForUpgrade := False;
  GServiceRestartedAfterUpgrade := False;

  if GServiceWasInstalled then
  begin
    ServiceExe := ExpandConstant('{app}\VytrixService.exe');
    if not FileExists(ServiceExe) then
    begin
      Result := 'O serviço VYTRIX está registado, mas VytrixService.exe não foi encontrado na instalação actual. Repara a instalação existente antes de actualizar.';
      exit;
    end;

    if (not Exec(ServiceExe, '--stop-for-update', ExpandConstant('{app}'), SW_HIDE, ewWaitUntilTerminated, ResultCode)) or
       (ResultCode <> 0) then
    begin
      Result := 'Não foi possível parar o serviço VYTRIX para actualizar os seus binários. Nenhum ficheiro foi substituído. Código: ' + IntToStr(ResultCode);
      exit;
    end;
    GServiceStoppedForUpgrade := True;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
  ServiceExe: String;
  ShouldInstallService: Boolean;
begin
  if CurStep = ssPostInstall then
  begin
    ShouldInstallService := GServiceWasInstalled or WizardIsTaskSelected('service');
    if ShouldInstallService then
    begin
      ServiceExe := ExpandConstant('{app}\VytrixService.exe');
      if FileExists(ServiceExe) and
         Exec(ServiceExe, '--install', ExpandConstant('{app}'), SW_HIDE, ewWaitUntilTerminated, ResultCode) and
         (ResultCode = 0) then
      begin
        GServiceRestartedAfterUpgrade := True;
      end
      else
      begin
        MsgBox('O VYTRIX foi instalado, mas o serviço privilegiado não conseguiu iniciar automaticamente.' + #13#10 +
               'Abre a aplicação, entra em Sistema e escolhe "Reparar / iniciar serviço". Código: ' + IntToStr(ResultCode),
               mbError, MB_OK);
      end;
    end;
  end;
end;

procedure DeinitializeSetup();
var
  ResultCode: Integer;
  ServiceExe: String;
begin
  // Se a instalação falhar depois de parar um serviço existente, tenta repô-lo.
  if GServiceStoppedForUpgrade and not GServiceRestartedAfterUpgrade then
  begin
    ServiceExe := ExpandConstant('{app}\VytrixService.exe');
    if FileExists(ServiceExe) then
      Exec(ServiceExe, '--install', ExpandConstant('{app}'), SW_HIDE, ewWaitUntilTerminated, ResultCode);
  end;
end;

function InitializeUninstall(): Boolean;
var
  ResultCode: Integer;
  ExecOK: Boolean;
  AppExe: String;
  ServiceExe: String;
  ServiceRegistered: Boolean;
begin
  Result := True;

  if MsgBox('O VYTRIX vai tentar restaurar as optimizações, a rede, os perfis de energia e as entradas de arranque antes de remover a aplicação.' + #13#10 + #13#10 +
            'Se alguma restauração falhar, a desinstalação será cancelada e os snapshots serão mantidos.' + #13#10 + #13#10 +
            'Queres continuar?', mbConfirmation, MB_YESNO) <> IDYES then
  begin
    Result := False;
    Exit;
  end;

  AppExe := ExpandConstant('{app}\VYTRIX.exe');
  ServiceExe := ExpandConstant('{app}\VytrixService.exe');
  ServiceRegistered := RegKeyExists(HKLM, 'SYSTEM\CurrentControlSet\Services\{#AppServiceName}');
  if not FileExists(AppExe) then
  begin
    MsgBox('O executável principal do VYTRIX não foi encontrado. A desinstalação foi cancelada para não remover ferramentas necessárias ao restauro local. Repara a instalação antes de tentar novamente.', mbError, MB_OK);
    Result := False;
    Exit;
  end;
  if ServiceRegistered and not FileExists(ServiceExe) then
  begin
    MsgBox('O serviço VYTRIX continua registado, mas VytrixService.exe não foi encontrado. A desinstalação foi cancelada para preservar o ledger SYSTEM. Repara a instalação/serviço antes de tentar novamente.', mbError, MB_OK);
    Result := False;
    Exit;
  end;

  if FileExists(AppExe) then
  begin
    ExecOK := Exec(AppExe, '--prepare-uninstall', ExpandConstant('{app}'), SW_HIDE, ewWaitUntilTerminated, ResultCode);
    if (not ExecOK) or (ResultCode <> 0) then
    begin
      MsgBox('Não foi possível restaurar todas as alterações locais do VYTRIX. A desinstalação foi cancelada.' + #13#10 +
             'Código: ' + IntToStr(ResultCode) + #13#10 +
             'Fecha a janela do VYTRIX e volta a executar o desinstalador. Se o problema persistir, abre a página Manutenção e resolve os snapshots pendentes.', mbError, MB_OK);
      Result := False;
      Exit;
    end;
  end;

  if FileExists(ServiceExe) then
  begin
    ExecOK := Exec(ServiceExe, '--uninstall', ExpandConstant('{app}'), SW_HIDE, ewWaitUntilTerminated, ResultCode);
    if (not ExecOK) or (ResultCode <> 0) then
    begin
      MsgBox('O Serviço VYTRIX não conseguiu restaurar o seu ledger ou remover-se com segurança. A desinstalação foi cancelada e os ficheiros de Recovery foram mantidos.' + #13#10 +
             'Código: ' + IntToStr(ResultCode), mbError, MB_OK);
      Result := False;
      Exit;
    end;
  end;
end;
