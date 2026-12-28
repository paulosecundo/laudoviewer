# Ligar o Natila Dicom Viewer ao PACS do trabalho

O Natila Dicom Viewer conversa com o PACS pelo protocolo DICOM (DIMSE). Há dois jeitos de trazer exames:

| Jeito | Como funciona | O que precisa |
|---|---|---|
| **C-GET** | o Natila Dicom Viewer pede e as imagens vêm pela mesma conexão | só o endereço do PACS. Nem todo PACS aceita |
| **C-MOVE** | o Natila Dicom Viewer pede e o PACS abre outra conexão para entregar | o PACS precisa ter esta estação cadastrada (AE, IP e porta) |

Além disso, com o **recebimento ligado**, o PACS, a modalidade ou outra estação podem **enviar** exames direto para
o Natila Dicom Viewer (por exemplo, a regra de roteamento "mandar toda mamografia para a estação do Dr. Fulano").

## 1. Dados para pedir à TI / ao fornecedor do PACS

- **AE Title, IP e porta do PACS** (ex.: `PACS_HOSP`, `10.0.0.20`, `104`).
- Se o PACS aceita **C-GET** (se aceitar, os passos 3 e 4 não são necessários para baixar).
- Pedir o cadastro **desta estação**: AE Title `LAUDOVIEWER` (ou outro de até 16 letras), o **IP do seu
  computador** (`ipconfig` no Prompt de Comando) e a porta `11112`, com permissão de consulta (C-FIND) e de
  destino de C-MOVE.

Use os nomes que a TI indicar: AE Title diferencia maiúsculas e minúsculas em alguns PACS.

## 2. Configurar no Natila Dicom Viewer

`Arquivo › Configurações › Banco e rede`:

1. **Esta estação:** AE Title e porta combinados com a TI. Marque "Ligar o recebimento ao abrir o programa" se o
   PACS for enviar exames por conta própria.
2. **PACS e estações remotas:** botão **Adicionar**, preencha nome, AE Title, IP e porta. Marque **C-GET** se o
   PACS aceitar. A coluna **Formato** diz como as imagens são pedidas no C-GET: **Automático** (padrão) oferece sem
   compressão e comprimido em contextos separados e, se o PACS falhar, tenta de novo só sem compressão;
   **Explicit VR Little Endian** e **Implicit VR Little Endian** pedem só sem compressão (o PACS converte), como em
   outros visualizadores; **JPEG sem perda** economiza rede, mas só funciona se o PACS tiver as imagens nesse formato
   ou souber converter.
3. **Testar conexão (C-ECHO).** Se responder, a rede e o AE estão corretos.

## 3. Liberar a porta no Firewall do Windows (para C-MOVE e recebimento)

Na instalação **para todos os usuários** (como administrador), marque a tarefa **"Liberar o recebimento de exames do
PACS no Firewall do Windows"**: o instalador cria a regra para o Natila Dicom Viewer nas redes privadas e de domínio. Se a rede
do serviço estiver classificada como **Pública** no Windows, a regra não vale: peça à TI para classificá-la como
privada/domínio ou para criar a regra também no perfil público.

Na primeira vez que o recebimento é ligado, o Windows pergunta se o Natila Dicom Viewer pode receber conexões: marque
**Redes privadas / de domínio** e permita. Se a pergunta não aparecer, crie a regra manualmente (Prompt de Comando
como administrador):

```bat
netsh advfirewall firewall add rule name="Natila Dicom Viewer DICOM" dir=in action=allow protocol=TCP localport=11112
```

## 4. Usar

`Ctrl+Shift+F` abre o **Banco de exames** na aba **PACS**. Preencha nome, ID ou período e clique em
**Consultar**. Selecione e clique em **Baixar** ou **Baixar e abrir** (ou dê duplo clique). A coluna "Neste
computador" mostra o que já foi baixado.

Sem nenhum filtro, a consulta traz só os exames **de hoje**, para não puxar o PACS inteiro.

**Exame anterior automático:** com a opção ligada (padrão), ao abrir qualquer exame o Natila Dicom Viewer consulta o
**primeiro PACS da lista** pelo ID do paciente, baixa o exame anterior mais recente (de preferência da mesma
modalidade) e o deixa aberto em segundo plano. Quando a barra de status avisar, pressione `K` para comparar.

**Enviar ao PACS:** na aba "Neste computador", selecione os exames e clique em **Enviar ao PACS...** (por exemplo,
um CD externo importado que precisa ir para o PACS do hospital). O PACS precisa aceitar envios desta estação.

## Problemas comuns

| Mensagem | Causa provável |
|---|---|
| "Falha ao conectar ... Connection refused" | IP ou porta errados, PACS desligado ou firewall da rede |
| "Association Rejected" | o PACS não reconhece o AE Title desta estação (peça o cadastro) |
| "O PACS não conhece o destino LAUDOVIEWER" | C-MOVE sem esta estação cadastrada no PACS. Peça o cadastro ou use C-GET |
| "O PACS não conseguiu se conectar a este computador..." ou "status 0xb000 / 0xa702 com N falhas" e 0 recebidas | C-MOVE: o PACS achou o exame mas não consegue abrir a conexão de volta. Confira no cadastro do PACS o AE, o **IP** (a mensagem mostra o deste computador) e a **porta** desta estação; libere a porta no Firewall do Windows; ou use **C-GET** |
| "O PACS se conectou a este computador, mas não enviou imagens" | o PACS chama outro AE Title ou usa uma compressão não aceita |
| "As imagens chegaram, mas N não puderam ser gravadas" | disco cheio ou pasta da biblioteca sem permissão de escrita |
| C-GET com muitas falhas e poucas recebidas ("...provavelmente por causa do formato") | o PACS escolheu um formato que não sabe gerar. Troque a coluna **Formato** para *Explicit VR Little Endian* (ou *Implicit*). Se não resolver, use C-MOVE com esta estação cadastrada |
| "Não foi possível abrir a porta 11112" | outro programa (outro visualizador) já usa a porta: escolha outra e avise a TI |
| Exame chega incompleto | o PACS usa uma compressão que o programa não abre (ex.: HTJ2K com DCMTK antigo). JPEG 2000 comum é aceito desde a v0.10. Peça ao PACS para enviar sem compressão ou em JPEG 2000/JPEG sem perda |
| Envio ao PACS de exame em JPEG 2000 recusado | o destino não aceita JPEG 2000 e o programa não recomprime: peça à TI para aceitar a sintaxe ou envie a partir do original |

## Privacidade e LGPD

Os exames baixados ficam na pasta da biblioteca (padrão: `Documentos\LaudoViewer\Biblioteca`). São dados
sensíveis de saúde: use computador com senha e disco criptografado (BitLocker), e apague do banco os exames que não
forem mais necessários. Para aulas e discussão de casos, use **Exportar anonimizado**.
