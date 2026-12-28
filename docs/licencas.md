# Licenças e instalador

O Natila Dicom Viewer só abre com uma **chave de licença** emitida pelo autor, e cada chave tem **data de validade**. As
chaves são assinadas digitalmente: o programa confere a assinatura com uma chave pública embutida e funciona sem
internet. Só quem tem o arquivo da **chave privada** consegue emitir licenças.

## Para quem recebe o programa

1. Baixe e rode `LaudoViewer-Instalador-x.y.z.exe`. Ele não pede senha de administrador (instala só para o seu
   usuário).
   - O Windows pode mostrar "O Windows protegeu o computador" (SmartScreen), porque o instalador não tem assinatura
     de código paga. Clique em **Mais informações › Executar assim mesmo**.
2. Leia o **aviso de uso não médico** e marque que concorda. Sem isso, a instalação não continua.
3. Cole a **chave de licença** (começa por `LV1-`). Se ainda não tiver a chave, deixe em branco: o programa pede a
   chave ao abrir.
4. Para ver a validade ou trocar a chave depois: **Ajuda › Licença e aviso de uso**.

Licença só para um computador: abra o programa sem chave. A janela de ativação mostra o **identificador do
computador** (`XXXX-XXXX-XXXX`, com botão Copiar). Envie esse código ao autor.

Quando faltarem 15 dias ou menos para o vencimento, o programa avisa ao abrir. Depois do vencimento, ele só abre com
uma chave nova. Os exames, medidas e configurações continuam no computador.

## Para o autor: Gerenciador de licenças

O `LaudoViewerLicencas.exe` vem no artefato **LaudoViewer-gerenciador-licencas** do GitHub Actions. Ele **não** vai
no instalador.

### A chave privada

O arquivo `laudoviewer-chave-privada.txt` é a sua "caneta" de assinar licenças.

- **Não compartilhe e não coloque no GitHub.** Quem tiver o arquivo emite licenças válidas.
- **Faça cópias de segurança**, por exemplo num pendrive guardado e no seu armazenamento em nuvem pessoal. Se perder
  o arquivo, não dá para emitir licenças novas para esta versão. Seria preciso criar outro par de chaves e publicar
  uma versão nova do programa, e as licenças antigas deixariam de valer.
- O registro das licenças emitidas fica em `licencas-emitidas.json`, na mesma pasta da chave. Faça cópia dele junto.

### Emitir uma licença

1. Abra o Gerenciador e clique em **Abrir chave privada...** (ele lembra o arquivo da próxima vez). A linha verde
   "É a chave desta versão do Natila Dicom Viewer" confirma que as licenças vão funcionar.
2. Preencha:
   - **Nome:** aparece para o usuário.
   - **Contato:** fica só no seu registro.
   - **Validade:** 30 dias, 90 dias, 6 meses, 1 ano, 2 anos ou uma data escolhida.
   - **Computador:** opcional; prende a licença a um computador.
3. Clique em **Emitir licença** e depois em **Copiar mensagem para enviar**. A mensagem já tem a chave, as instruções
   e o lembrete de uso não médico.

### Acompanhar e renovar

A tabela **Licenças emitidas** mostra a situação de cada uma (válida, vence em poucos dias, vencida).

- **Renovar...:** preenche o formulário com os mesmos dados e uma validade nova, contada a partir do vencimento
  atual. Clique em Emitir e envie a chave nova.
- **Exportar CSV...:** gera uma planilha para o Excel.
- **Não há como cancelar uma chave já enviada,** porque o programa funciona sem internet. O controle é a validade:
  prefira prazos curtos (por exemplo, 90 dias) e renove para quem deve continuar usando.

### Trocar o par de chaves

Isso só é necessário se a chave privada vazar ou se perder.

1. Use **Criar novo par de chaves...**, que gera um arquivo novo e mostra a chave pública.
2. Troque o valor em `src/core/LicensePublicKey.h` pela chave pública nova e publique uma versão nova.

As licenças emitidas com a chave antiga não valem na versão nova.

## Como funciona (técnico)

- **Formato:** `LV1-` + base64url do texto da licença com a assinatura EdDSA de 64 bytes, feita com a biblioteca
  Monocypher, de domínio público, em `third_party/monocypher`.
- **Texto da licença:** identificador, nome, data de emissão, validade e computador (opcional).
- **Identificador do computador:** hash BLAKE2b do MachineGuid do Windows.
- **Onde fica gravada:** em `HKCU\Software\LaudoViewer\LaudoViewer\licenca`, junto com o aceite do aviso e o último
  dia de uso.
- **Relógio atrasado:** a licença é recusada se a data do computador for anterior à emissão ou ao último uso
  registrado. Assim, atrasar o relógio não "renova" uma licença vencida.
- **Limite da proteção:** é suficiente para compartilhar com colegas, mas não é proteção contra pirataria
  determinada. O código é aberto e alguém com conhecimento técnico pode recompilar o programa sem a verificação.
- **Instalador:** Inno Setup (`installer/LaudoViewer.iss`), gerado no CI do Windows. Ao fim da cópia, ele roda
  `LaudoViewer.exe --aceitar-aviso` e `LaudoViewer.exe --ativar CHAVE`. Os códigos de saída são: 0 ativada,
  2 inválida, 3 vencida, 4 outro computador, 5 data errada.
- **Instalação silenciosa:** `LaudoViewer-Instalador-x.y.z.exe /VERYSILENT /CHAVE=LV1-...`.
- **Versão pública:** a cada tag `v*` enviada ao GitHub, o CI publica o instalador na página *Releases*, que dá para
  baixar sem conta no GitHub.
