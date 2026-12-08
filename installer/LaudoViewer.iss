; Instalador do LaudoViewer (Inno Setup 6). Gerado no CI do Windows:
;   ISCC.exe /DAppVersion=0.21.0 /DDistDir=..\dist\LaudoViewer installer\LaudoViewer.iss
; Instala por usuário (sem pedir administrador), mostra o aviso de uso não médico (é preciso aceitar) e pede a
; chave de licença, que é conferida pelo próprio LaudoViewer.exe ao fim da cópia (--ativar).
; Instalação silenciosa: LaudoViewer-Instalador.exe /VERYSILENT /CHAVE=LV1-...
; Atualização automática (feita pelo próprio LaudoViewer): /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /CLOSEAPPLICATIONS
;   /CURRENTUSER (ou /ALLUSERS) [/RELANCAR=1]; instala por cima na mesma pasta, mantendo licença e configurações.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef DistDir
  #define DistDir "..\dist\LaudoViewer"
#endif

[Setup]
AppId={{6E0B4C0A-6B1F-4C55-9C7E-2D7A5B1C9F31}
AppName=LaudoViewer
AppVersion={#AppVersion}
AppVerName=LaudoViewer {#AppVersion}
AppPublisher=Paulo Secundo
AppPublisherURL=https://github.com/paulosecundo/laudoviewer
DefaultDirName={autopf}\LaudoViewer
DefaultGroupName=LaudoViewer
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile=aviso-de-uso.txt
OutputDir=Output
OutputBaseFilename=LaudoViewer-Instalador-{#AppVersion}
SetupIconFile=..\resources\laudoviewer.ico
UninstallDisplayIcon={app}\LaudoViewer.exe
UninstallDisplayName=LaudoViewer {#AppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes

[Languages]
Name: "ptbr"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Messages]
ptbr.WizardLicense=Aviso de uso não médico
ptbr.LicenseLabel=Leia com atenção antes de continuar.
ptbr.LicenseLabel3=O LaudoViewer não é dispositivo médico. Para instalar, é preciso aceitar o aviso abaixo.
ptbr.LicenseAccepted=Li e &concordo com o aviso de uso não médico
ptbr.LicenseNotAccepted=&Não concordo

[Tasks]
Name: "desktopicon"; Description: "Criar atalho na área de trabalho"; GroupDescription: "Atalhos:"
; Só na instalação para todos os usuários (administrador): libera o recebimento de exames (C-MOVE do PACS)
Name: "firewall"; Description: "Liberar o recebimento de exames do PACS no Firewall do Windows (C-MOVE)"; GroupDescription: "Rede:"; Check: IsAdminInstallMode

[Files]
Source: "{#DistDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "aviso-de-uso.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\LaudoViewer"; Filename: "{app}\LaudoViewer.exe"
Name: "{autoprograms}\Aviso de uso do LaudoViewer"; Filename: "{app}\aviso-de-uso.txt"
Name: "{autodesktop}\LaudoViewer"; Filename: "{app}\LaudoViewer.exe"; Tasks: desktopicon

[Run]
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""LaudoViewer DICOM"""; Flags: runhidden; Tasks: firewall
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall add rule name=""LaudoViewer DICOM"" dir=in action=allow protocol=TCP program=""{app}\LaudoViewer.exe"" profile=domain,private enable=yes"; Flags: runhidden; Tasks: firewall
Filename: "{app}\LaudoViewer.exe"; Description: "Abrir o LaudoViewer"; Flags: nowait postinstall skipifsilent
; Atualização automática ("Instalar agora"): o programa roda o instalador em silêncio com /RELANCAR=1 e é reaberto ao fim
Filename: "{app}\LaudoViewer.exe"; Flags: nowait; Check: ShouldRelaunch

[UninstallRun]
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""LaudoViewer DICOM"""; Flags: runhidden; RunOnceId: "RemoverFirewall"; Tasks: firewall

[Code]
var
  KeyPage: TInputQueryWizardPage;

function ShouldRelaunch: Boolean;
begin
  Result := ExpandConstant('{param:RELANCAR|0}') = '1';
end;

function CleanKey(const S: String): String;
var
  I: Integer;
  C: Char;
begin
  Result := '';
  for I := 1 to Length(S) do
  begin
    C := S[I];
    if ((C >= 'A') and (C <= 'Z')) or ((C >= 'a') and (C <= 'z')) or ((C >= '0') and (C <= '9')) or (C = '-') or (C = '_') then
      Result := Result + C;
  end;
end;

procedure InitializeWizard;
begin
  KeyPage := CreateInputQueryPage(wpLicense,
    'Chave de licença',
    'Cole a chave que você recebeu do autor do LaudoViewer.',
    'A chave começa por LV1-. Se ainda não tiver a chave, deixe em branco: o programa pede a chave ao abrir.' + #13#10#13#10 +
    'Se a licença for só para este computador, abra o programa sem chave: a janela de ativação mostra o ' +
    'identificador do computador para você enviar ao autor.');
  KeyPage.Add('Chave de licença:', False);
  KeyPage.Values[0] := ExpandConstant('{param:CHAVE|}');
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  K: String;
begin
  Result := True;
  if CurPageID = KeyPage.ID then
  begin
    K := CleanKey(KeyPage.Values[0]);
    if (K <> '') and (Pos('LV1-', Uppercase(K)) <> 1) then
    begin
      MsgBox('Isto não parece uma chave do LaudoViewer: ela começa por LV1-. Copie a chave inteira ou deixe o campo em branco.', mbError, MB_OK);
      Result := False;
    end;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  K, Msg: String;
  Code: Integer;
begin
  if CurStep <> ssPostInstall then
    exit;
  // o aviso foi aceito na página anterior (ou, na instalação silenciosa, ao usar o instalador)
  Exec(ExpandConstant('{app}\LaudoViewer.exe'), '--aceitar-aviso', '', SW_HIDE, ewWaitUntilTerminated, Code);
  K := CleanKey(KeyPage.Values[0]);
  if K = '' then
    exit;
  if not Exec(ExpandConstant('{app}\LaudoViewer.exe'), '--ativar ' + K, '', SW_HIDE, ewWaitUntilTerminated, Code) then
    Code := -1;
  case Code of
    0: Msg := '';
    2: Msg := 'A chave de licença é inválida (alterada ou não emitida pelo autor).';
    3: Msg := 'A chave de licença está vencida. Peça uma nova ao autor.';
    4: Msg := 'A chave de licença foi emitida para outro computador.';
    5: Msg := 'A data do computador está errada (anterior à emissão da licença). Acerte a data e a hora do Windows.';
  else
    Msg := 'Não foi possível conferir a chave de licença.';
  end;
  if Msg <> '' then
    SuppressibleMsgBox(Msg + #13#10#13#10 + 'O LaudoViewer foi instalado e vai pedir a chave ao abrir.', mbInformation, MB_OK, IDOK);
end;
