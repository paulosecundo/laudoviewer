# Changelog

## [0.53.0] — 2026-12-28

- **O programa agora se chama Natila Dicom Viewer** (antes, LaudoViewer): janelas, tela inicial, atalhos, instalador, laudos
  e avisos. Licença, configurações, exames e atualização automática continuam valendo, sem precisar ativar de novo.

## [0.52.0] — 2026-12-23

- **Trocar quadros de lugar:** aproxime o mouse do canto superior esquerdo do quadro (o cursor vira duas setas) e arraste
  até o outro. Corte, zoom, janela e medidas vão junto. Vale também entre as duas janelas.

## [0.51.0] — 2026-12-23

- **TAGS DICOM na imagem à sua escolha:** em *Configurações › Textos na imagem*, escolha as TAGS, o canto, o rótulo e a
  ordem. O padrão já inclui TR e TE embaixo à esquerda, e a hora da série e o espaçamento entre cortes em cima à direita.
- Também dá para desligar os textos do próprio programa, como ID, zoom e matriz.

## [0.50.0] — 2026-12-23

- **Nome da série embaixo de cada quadro**, em destaque e com letra um pouco maior que a do rótulo ATUAL / ANTERIOR. Liga e
  desliga em *Visualizar › Nome da série nos quadros*.

## [0.49.0] — 2026-12-23

- **Sincronizar a rolagem após ajuste manual do corte:** *Visualizar › Sincronizar a partir dos cortes atuais*
  (`Ctrl+Alt+D`) mantém ao rolar a diferença entre os quadros, inclusive entre séries do mesmo exame. **Alt + roda** acerta
  só o quadro sob o mouse. O quadro avisa quando a rolagem está ajustada, e *Zerar ajuste manual da rolagem* desfaz.
- O alinhamento à mão da comparação (`Ctrl+Alt+K`) não se perde mais ao trocar o layout.

## [0.48.0] — 2026-12-22

- **Subtração manual: correção do movimento entre cortes.** O campo *Entre cortes* (ou `Alt` + arrastar na imagem) busca o
  pré-contraste em outra profundidade, com interpolação entre os cortes vizinhos, e se combina com o deslocamento e o giro
  no plano. Vale para um corte, os seguintes ou todos, e a janela mostra qual corte do pré está em uso.

## [0.47.0] — 2026-12-22

- **Subtração manual do dinâmico (`Ctrl+Alt+S`):** escolha a série com contraste e o pré-contraste (por exemplo, fase 1
  menos fase 0). Se houve movimento, corrija arrastando a imagem no próprio quadro, com deslocamento e giro, só naquele
  corte, nele e nos seguintes ou em todos. A subtração é refeita na hora, com campos para ajuste fino e um indicador de
  resíduo para comparar os ajustes.

## [0.46.0] — 2026-12-22

- **Pesquisa na lista de estudos e séries (`Ctrl+F`):** a barra no topo da lista filtra enquanto você digita, por
  descrição, plano, modalidade, número da série, exame, data ou paciente, sem diferenciar acentos. Aceita várias palavras
  em qualquer ordem ("t2 sag"). `↑` `↓` escolhem, `Enter` abre no quadro ativo e `Esc` limpa.

## [0.45.1] — 2026-12-22

- **Correção: imagens que sumiam dos outros quadros** ao dar zoom ou ao ampliar com duplo clique, com *Sincronizar
  zoom/posição* ligado. Ao voltar do duplo clique, cada quadro recupera exatamente o zoom e a posição que tinha. A
  sincronização agora mantém o mesmo ponto da imagem no centro em quadros de tamanhos diferentes, sem deixá-la sair.
- Mudar o tamanho do quadro (layout, painéis ou janela) mantém o mesmo ponto da imagem no centro.

## [0.45.0] — 2026-12-22

- **Colapso vertebral (`Ctrl+Alt+V`, em *Ferramentas › Medidas guiadas*):** calcula o percentual de redução da altura do
  corpo vertebral. Marque a menor altura do corpo colapsado e a altura das vértebras normais acima e abaixo (ou a altura
  posterior do próprio corpo). O resultado traz o percentual, o grau de Genant e a frase pronta para o laudo, com o nome
  da vértebra vindo do contador de vértebras ou escolhido na lista.

## [0.44.0] — 2026-12-22

- **Copiar a imagem do quadro para outros programas (`Ctrl+C`):** a imagem do quadro ativo vai para a área de
  transferência e pode ser colada no Word, e-mail, WhatsApp etc., sem salvar antes. Corrige o caso em que, com uma medida
  selecionada (toda medida recém-feita fica selecionada), só o texto dela era copiado. A medida continua sendo copiada
  junto, para `Ctrl+V` em outra imagem; o texto dela está em *Copiar para o laudo*, no painel de medidas.
- A imagem copiada tem até o dobro da resolução da tela e sai sem a borda do quadro e sem o destaque da seleção.
- Janela 3D: botão **Copiar** e `Ctrl+C`.

## [0.43.0] — 2026-12-22

- **Distância em 3D:** com a ferramenta Distância (`D`), clique num ponto, role até outro corte e clique no segundo: a
  medida é a distância real no paciente, contando o espaço entre os cortes. O valor muda ao vivo durante a rolagem; a
  linha tracejada aparece em todos os cortes entre os dois pontos. Vale para TC, RM e MPR.
- A distância comum também pode ser feita com dois cliques no mesmo corte. Arrastar continua funcionando como antes.

## [0.42.0] — 2026-12-21

- **Lista de estudos e séries mais fácil de percorrer:** cada passo da roda anda cerca de meia série, com movimento
  suave (antes pulava três séries inteiras). As séries que estão nos quadros têm contorno na miniatura: laranja a do
  quadro ativo, azul as dos outros. A lista não volta mais ao topo quando chegam séries ou se cria uma reconstrução.
- **Alinhar TC de crânio no próprio quadro:** não abre mais a janela do MPR nem muda o layout. Alinha o plano que está
  no quadro ativo (axial, coronal ou sagital), no mesmo nível, com a mesma janela e espessura.
- **Distribuição dos quadros ao reabrir o exame, corrigida:** em exames com muitas séries, a distribuição gravada podia
  ser descartada porque as séries dela ainda não tinham sido lidas, ou voltar com outra série de mesma descrição. Agora
  cada série entra no seu quadro conforme é lida. Também voltam as reconstruções (plano, oblíquo, modo e espessura), os
  quadros vazios, as sequências separadas à mão e o exame anterior ao lado (quando for aberto). A distribuição também é
  gravada ao abrir outro exame.

## [0.41.0] — 2026-12-21

- **ATUAL / ANTERIOR em cada quadro:** no topo de cada imagem aparece se ela é do exame atual ou de um anterior do
  mesmo paciente: **ATUAL** para a data mais recente (ou a do dia), **ANTERIOR 1**, **ANTERIOR 2**, **ANTERIOR 3**...
  para os mais antigos, com a data ao lado. Exames do mesmo dia recebem o mesmo rótulo e a numeração se refaz ao
  abrir ou fechar exames. Vale também nas páginas de comparação e de mamografia ("ANTERIOR 1 · 05/06/2026 (há 6
  meses)"). Pode ser desligado em *Visualizar › Rótulo ATUAL / ANTERIOR nos quadros*.

## [0.40.0] — 2026-12-21

- **Copiar e colar medidas (`Ctrl+C` / `Ctrl+V`)** entre imagens do mesmo quadro e de outros quadros: a medida
  recém-desenhada ou clicada fica selecionada (verde; `Esc` tira a seleção). No mesmo exame e plano a cópia cai na
  mesma posição do paciente (ex.: a mesma ROI nas fases do dinâmico); em outro plano ou exame mantém o tamanho em mm.
  Vale para todas as medidas, inclusive elipse, polígono fechado e ROI à mão livre. Sem medida selecionada, `Ctrl+C`
  continua copiando a imagem (também em *Arquivo › Copiar imagem*).
- **Curva de realce com qualquer ROI:** além de elipse e retângulo, polígono fechado e ROI à mão livre. Usa a ROI
  selecionada (ou a última desenhada).
- **Shift + arrastar = zoom e Ctrl + arrastar = mover** com o botão esquerdo, em qualquer ferramenta (antes Shift
  era janela/nível). Trocáveis em *Ferramentas › Shift + arrastar* e *Ctrl + arrastar*; a escolha fica gravada.

## [0.39.3] — 2026-12-21

- **Linhas de referência menos poluídas:** cada quadro mostra só a linha do corte da imagem em análise (o quadro
  ativo), e não mais as de todas as séries abertas. Clicar em outro quadro passa a mostrar a posição dele nos demais
  planos.

## [0.39.2] — 2026-12-16

- **Zoom sincronizado só entre séries do mesmo plano:** com *Sincronizar zoom/posição* ligado, o zoom e a posição de
  um quadro passam apenas para os quadros no mesmo plano principal (axial com axial, coronal com coronal, sagital com
  sagital; oblíquos contam pelo plano mais próximo, inclusive reconstruções MPR). Radiografias e mamografias, sem
  orientação, continuam sincronizando entre si.

## [0.39.1] — 2026-12-10

- **Pivotar não troca mais o plano nos extremos:** ao passar de 45° ou 90°, a orientação automática da tela (giro e
  espelhamento) era recalculada e a imagem "pulava" para outro plano. Agora a apresentação fica fixa durante todo o
  giro, que é contínuo em qualquer ângulo, e os eixos de giro seguem a tela como o usuário a vê (inclusive com a
  imagem girada ou espelhada).

## [0.39.0] — 2026-12-10

- **Pivotar (swivel) substitui o oblíquo orbital** (`Shift+B`, aba Reconstrução): o clique fixa o pivô no ponto do
  paciente sob o mouse e arrastar gira o plano do quadro em torno dele, com o ponto parado no mesmo lugar da tela
  (antes o giro era sempre em torno do centro do quadro). Alvo laranja marca o pivô; novo clique troca o ponto;
  `Shift` + arrastar gira no próprio plano. Ícone novo.

## [0.38.0] — 2026-12-09

- **Download do PACS corrigido para PACS que não convertem compressão:** antes o programa oferecia todos os formatos
  num único contexto, com JPEG-LS primeiro; alguns PACS escolhiam essa compressão sem saber gerá-la, e quase todas as
  imagens falhavam (ex.: "status 0xb000, 1163 falha(s), 1 recebida(s)"). Agora, no C-GET, os formatos sem
  compressão, comprimidos sem perda e com perda vão em contextos separados; e no recebimento do C-MOVE o formato sem
  compressão é o preferido quando o PACS oferece vários de uma vez.
- **Coluna "Formato" no cadastro do PACS** (*Configurações › Banco e rede*): Automático, Explicit VR Little Endian,
  Implicit VR Little Endian ou JPEG sem perda. No Automático, se o PACS falhar, o programa tenta de novo sozinho só
  sem compressão.
- A mensagem de erro mostra se o download foi por C-GET ou C-MOVE, e a lista de PACS do banco indica os que usam C-GET.

## [0.37.0] — 2026-12-08

- **Atualização automática pela internet:** uma vez por dia o programa procura versão nova na página de versões do
  GitHub, baixa o instalador em segundo plano, confere a soma SHA-256 e instala em silêncio ao fechar (ou na hora, em
  *Instalar agora*, reabrindo o programa). Licença, configurações, protocolos e exames são mantidos.
- *Ajuda › Procurar atualizações...* e opção para desligar em *Configurações › Visualização*.
- Cada versão marcada publica o instalador, a soma de verificação e as novidades do CHANGELOG na página de versões.

## [0.36.0] — 2026-12-08

- **Abas padrão reorganizadas:** *Início* (arquivos, layout, janela, rolar/mover/zoom, girar, espelhar, restaurar,
  sincronizações, configurações), *Medidas*, *Avançadas* (anterior, MPR, 3D, volumetria, lesão, imagem-chave) e
  *Reconstrução*. Quem já personalizou a barra mantém a sua; *Restaurar padrão* aplica a nova.
- **Atalhos:** Rolar imagens passa a `R` (antes `G`); Distância continua em `D`; Restaurar visualização passa a `Shift+R`.
- **Ícones para todos os comandos** dos menus: Visualizar (girar, espelhar, inverter, restaurar, sincronizações, cine,
  textos, linhas, tela cheia, painéis), medidas guiadas (joelho, carótida, rim, derrame, costelas), layouts (grade
  desenhada), arquivos, protocolos, reconstrução e ajuda. Nomes curtos sob os ícones na barra.

## [0.35.0] — 2026-12-08

- **Barra de ferramentas em abas**, pelos grupos da barra: **Início** (arquivos, layout, sincronização, janelas),
  **Medidas** (ferramentas de navegação e de medida), **Reconstrução** (MPR, 3D, alinhar crânio e a antiga segunda
  linha: plano, fino/média/MIP/MinIP e espessura) e **Análise** (mamografia, anterior, volumetria, lesão, medidas
  guiadas, calculadoras, RECIST, laudo). As abas podem ser criadas, renomeadas e reorganizadas em *Personalizar barra*.
- **`F8`** oculta/mostra a barra de ferramentas; **`F9`** oculta/mostra *Estudos e séries*; **`Shift+F9`**, *Medidas e
  imagens-chave*. Também em *Visualizar* e na seção *Painéis* do menu *Janela*.
- Ícones para calculadoras, RECIST, laudo e medidas guiadas.

## [0.34.0] — 2026-12-08

- **Medidas guiadas** (*Ferramentas › Medidas guiadas*): a janela pede cada passo e monta a frase para copiar ou
  inserir no laudo.
  - **TA-GT** (`Ctrl+Alt+T`): linha condilar posterior, garganta troclear e tuberosidade anterior da tíbia, em cortes
    diferentes; distância ao longo da linha condilar, com a faixa de referência.
  - **NASCET / ECST** (`Ctrl+Alt+N`): luz residual, carótida interna distal e bulbo (opcional), com o grau da estenose.
  - **Cálculo renal** (`Ctrl+Alt+J`): maior diâmetro, densidade média e máxima (UH) e grupamento calicinal sugerido
    pelos polos do rim, numa frase pronta.
  - **Derrame pleural** (`Ctrl+Alt+P`): volume pela espessura máxima no plano axial (fórmula de Hazlinger et al., 2014).
  - **Contador de arcos costais** (`Ctrl+Alt+C`): cada clique marca o arco seguinte, à direita ou à esquerda.
- **ROI à mão livre** (`Shift+F`): contorno desenhado arrastando; área, perímetro, média, DP, mín/máx.
- **Quadro de texto das medidas arrastável**, com linha até a medida; duplo clique devolve ao lugar.
- **Alinhar TC de crânio** (`Ctrl+Alt+A`): plano médio sagital por simetria e inclinação pelo eixo CA-CP; abre axial,
  coronal e sagital alinhados.
- **Botão Janela** na barra para abrir uma segunda janela do programa.

## [0.33.0] — 2026-12-07

- **Separar sequências agrupadas** (`Ctrl+F5`, *Reconstrução › Separar sequências da série*): difusão com vários b,
  em fase / fora de fase, Dixon, multieco, dinâmico e localizador em 3 planos gravados numa série só viram séries
  próprias, que abrem em quadros acrescentados ao layout aberto (vazios primeiro, depois a grade cresce). Critério
  automático (plano, b, tipo de imagem, TE, fase, repetição) ou escolhido em *Separar sequências por*.
- A separação automática da indexação passa a chamar "em fase" / "fora de fase" (ou o TE) em vez de "fase 1/2".

## [0.32.0] — 2026-12-07

- **Salvar a tela como protocolo de visualização** (`Ctrl+Alt+L` ou *Protocolos › Salvar a tela como protocolo...*):
  grade, série de cada quadro, reconstruções (plano, MIP/MinIP/média e espessura) e, na TC, a janela de cada quadro,
  repetidas ao abrir exames do mesmo tipo. O diálogo mostra o que vai em cada quadro e permite ajustar a modalidade
  e o tipo de exame.
- **Replicação mais confiável em outros exames:** as séries são achadas por descrição parecida (ex.: "AX T2 FSE 4mm"
  → "T2 TSE TRA"), sem contar plano, espessura e números, com peso maior para T1/T2/FLAIR/DWI/pós/fases; o tipo de
  exame é gravado por palavras-chave (ex.: "cranio") em vez da descrição inteira. Protocolo com reconstruções vale
  também para TC com uma série só; em empate, vale o protocolo mais recente.

## [0.31.1] — 2026-12-07

- **Rolagem sincronizada mais fluida:** cada quadro pré-carrega a própria série (antes, abrir uma série cancelava o
  pré-carregamento das outras, e os quadros sincronizados liam do disco a cada passo). O pré-carregamento recomeça
  de onde a rolagem está depois de um pulo e continua quando o cache está cheio, trocando as imagens usadas há
  mais tempo. Os quadros que acompanham leem em segundo plano o que faltar, sem travar o quadro rolado.

## [0.31.0] — 2026-12-07

- **MPR em janela separada:** `Ctrl+M` / `Ctrl+Shift+M` abrem o MPR numa janela própria (na outra tela, se houver);
  a janela principal mantém a série e a distribuição. Opção em *Configurações* para voltar ao MPR na própria janela.
- **Reajustar elipse, retângulo e distância:** bolinhas nas bordas mudam a largura/altura e a do centro move a
  medida; o meio da distância move a régua inteira.
- **Círculo perfeito com Shift:** segurando Shift durante o desenho da elipse (ou ao arrastar uma borda), a medida
  vira círculo, com o diâmetro "Ø" no texto; no retângulo, quadrado.
- **`Shift+X`** oculta e mostra as linhas de referência e os eixos do MPR.

## [0.30.1] — 2026-12-07

- **Erros ao baixar do PACS explicados:** em vez de "status 0xb000 (N falhas)", a mensagem diz onde parou: o PACS não
  conseguiu se conectar de volta (com o IP e a porta desta estação para cadastrar no PACS), conectou mas não enviou
  imagens, ou as imagens chegaram e não puderam ser gravadas; no C-GET, sugere C-MOVE.
- **Instalador:** tarefa opcional que libera o recebimento de exames no Firewall do Windows (instalação como
  administrador).

## [0.30.0] — 2026-12-05

- **Exportar vídeo** (`Ctrl+Alt+E`): o cine do quadro ativo como está na tela, em **MP4 (H.264)**, **GIF animado** ou
  **AVI (Motion JPEG)**, com velocidade, trecho de imagens e ida e volta. MP4 pelo Media Foundation do Windows,
  sem instalar nada.
- **Vídeo da rotação 3D:** botão *Vídeo...* no Volume 3D grava uma volta completa.

## [0.29.0] — 2026-12-05

- **Medidas com o mesmo nome entre exames:** as medidas com diâmetro ficam gravadas por exame; ao medir no
  controle, a medida no mesmo lugar do exame anterior do paciente dá o nome (*Lesão 1*...) e o painel mostra o
  valor anterior, a data e a variação. Nome pelo botão direito no painel de medidas; nome no rótulo da imagem e no
  texto copiado para o laudo.

## [0.28.0] — 2026-12-05

- **Volumetria de baço e rins** na janela de volumetria (`Ctrl+Shift+V`, campo *Órgão*): cada órgão com a própria
  segmentação e correções; baço com eixos principais, índice esplênico e alerta de esplenomegalia; rins com volume,
  eixos e volume renal relativo. Os resultados reúnem todos os órgãos calculados.

## [0.27.0] — 2026-12-05

- **Comparação com exame anterior** (`K`): se o anterior não estiver aberto, é aberto da biblioteca (mesmo paciente);
  *Protocolos › Comparar com...* escolhe entre os anteriores; os cortes são **alinhados pela anatomia** (perfil do
  corpo e dos ossos); a legenda mostra o intervalo ("há 6 meses"); `Ctrl+Alt+K` alinha à mão.
- **Acompanhamento de lesões RECIST 1.1 / mRECIST** (`Ctrl+Alt+R`): lesões-alvo × exames, soma, variação do basal e
  do nadir, lesões não-alvo e novas, resposta (RC/RP/DE/DP) e resumo para o laudo; gravado por paciente.
- **Estatísticas das ROIs** (`Ctrl+Shift+R`): tabela com área, média, DP, mediana, mín., máx. e pixels, histograma,
  CSV, inserir no laudo, cópia da ROI para as outras séries no mesmo lugar e **washout adrenal** com 3 ROIs (nova
  calculadora).

## [0.26.0] — 2026-12-05

- **Fechar exame** sem fechar o programa (`Ctrl+W`; `Ctrl+Alt+W` fecha todos). Sem exames, volta à tela inicial.
- **Distribuição dos quadros gravada por exame:** ao reabrir o mesmo exame, a grade e a série/imagem de cada quadro
  voltam como estavam; o próximo exame abre na última grade usada.
- **Layouts salvos com nome** (vários): `Ctrl+Alt+L` guarda a grade e a série de cada quadro; aplicar em
  *Layout › Layouts salvos*, ou automaticamente nos exames do mesmo tipo.
- **Exportar exame anonimizado** direto da janela principal (*Arquivo*), do exame inteiro ou só da série ativa.
- **Limpeza automática da biblioteca:** apaga exames com mais de N dias (*Configurações › Banco e rede*).
- **Recuperação após travamento:** na abertura seguinte, oferece reabrir os exames, os quadros e as medidas.

## [0.25.1] — 2026-12-05

- **Orientação automática dos cortes:** séries gravadas em outra orientação (ex.: RM de mamas) aparecem com anterior
  para cima e a direita do paciente à esquerda do quadro (coronal: cabeça para cima; sagital: anterior à esquerda).
  `R` volta a essa orientação. Pode ser desligada em *Configurações*.
- Teste do overlay ajustado às fontes do Windows.

## [0.25.0] — 2026-12-05

- **Laudo** (`Ctrl+Shift+E`, *Ferramentas › Laudo*):
  - **Modelos** por tipo de exame, escolhidos pela modalidade e pela descrição, com campos preenchidos sozinhos
    (paciente, idade, sexo, data, exame, medidas, médico...). Oito modelos de exame normal para começar, editáveis.
  - **Macros:** `@chave` e espaço inserem a frase (ex.: `@normal`, `@esteatose`).
  - **Inserir medidas**, **imagens-chave** e o resultado das **calculadoras** (*Inserir no laudo*).
  - **Exportar PDF e Word (.docx)** com cabeçalho da clínica e do paciente e rodapé.
  - Rascunho guardado por exame.

## [0.24.0] — 2026-12-05

- **MPR curvo** (`Ctrl+Shift+U`, *Reconstrução › MPR curvo pelo trajeto*): desenhe o trajeto de um vaso, ureter,
  colédoco ou da coluna com o polígono aberto e a reconstrução abre ao lado com o trajeto esticado. Rolar as imagens
  gira o corte em torno do trajeto (10° por imagem). Distâncias ao longo e através do trajeto são reais.

## [0.23.1] — 2026-12-05

- **Anotação de texto** (`Shift+T`, ícone "T"): clique e escreva; arrastando, cria uma seta apontando para o achado
  com o texto na outra ponta. Aceita várias linhas. Arrastar um texto já colocado o move. As anotações entram na
  lista de medidas e saem nas imagens copiadas e exportadas.

## [0.23.0] — 2026-12-05

- **Calculadoras** (`Ctrl+Shift+K`, *Ferramentas › Calculadoras*): Fleischner 2017, Lung-RADS v2022, ACR TI-RADS,
  BI-RADS (5ª edição), LI-RADS TC/RM v2018, PI-RADS v2.1, Bosniak 2019 e O-RADS US v2022. Mostram a categoria, o
  risco e a conduta sugerida, com uma frase editável para copiar para o laudo; **Usar última medida** preenche o
  tamanho com a medida mais recente.

## [0.22.2] — 2026-12-05

- **Textos dos cantos sem sobreposição** em quadros estreitos (MPR em 3 ou 4 quadros, grades 3×3): cada linha usa a
  largura que sobra do canto oposto e é abreviada com "…" quando não cabe; em quadros baixos, saem primeiro as linhas
  menos importantes (instituição, posição). O centro da borda fica livre para a letra de orientação, e a letra fica
  um pouco menor em quadros pequenos.

## [0.22.1] — 2026-12-04

- **Ativação mais tolerante:** aceita a mensagem inteira colada (texto antes e depois da chave) e a chave quebrada em
  várias linhas pelo e-mail.
- **Gerenciador de licenças:** abre a chave privada mesmo depois de salva pelo Bloco de Notas (BOM e quebras de
  linha do Windows).

## [0.22.0] — 2026-12-04

- **Tela inicial** quando nenhum exame está aberto: atalhos para abrir pasta, CD/DVD, arquivo .zip, banco de exames e
  PACS; lista dos **exames recentes** (paciente, modalidade, descrição, data e número de imagens), que reabre com duplo
  clique; validade da licença e o aviso de uso não médico. Exames que não estão mais disponíveis (CD fora da unidade)
  aparecem apagados. Respeita *ocultar dados do paciente*.
  - *Arquivo › Tela inicial* (`Alt+Home`) volta a ela com um exame aberto; **Voltar ao exame** retorna.
  - Botão direito remove um exame da lista; **Limpar lista** apaga todos.
- **Arquivo › Abrir CD/DVD:** procura o DICOMDIR nas unidades conectadas e abre direto (com mais de um, pergunta).
- **Arquivo › Abrir .zip.**
- **MIP, MinIP e média mais rápidos ao rolar:** os cortes finos que compõem a espessura ficam guardados na memória, e
  cada passo da rolagem só calcula o corte novo e combina (cerca de 10 vezes mais rápido).

## [0.21.0] — 2026-12-04

- **Instalador para Windows** (Inno Setup), gerado no CI: instala por usuário, sem pedir administrador, com atalhos
  no menu Iniciar e, se escolhido, na área de trabalho. Mostra o **aviso de uso não médico**, que é preciso aceitar,
  e pede a **chave de licença**. Também pode ser usado em instalação silenciosa (`/VERYSILENT /CHAVE=...`).
- **Licenças com validade:** o programa só abre com uma chave assinada pelo autor. Cada chave tem nome, data de
  emissão, data de vencimento e, se o autor quiser, o computador em que vale.
  - **Ativação:** pelo instalador ou na janela de ativação, que mostra o identificador do computador.
  - **Vencimento:** o programa avisa 15 dias antes e confere de hora em hora quando fica aberto por dias.
  - **Relógio atrasado:** a licença é recusada se a data do computador for anterior à emissão ou ao último uso.
  - Ver ou trocar a chave: *Ajuda › Licença e aviso de uso*.
- **Gerenciador de licenças** (ferramenta do autor, fora do instalador): abre ou cria a chave privada; emite
  licenças de 30 dias, 90 dias, 6 meses, 1 ano, 2 anos ou até uma data escolhida; mantém o registro com a situação de
  cada uma. Também renova, copia a mensagem pronta para enviar e exporta CSV.
- **Aviso de uso não médico** no instalador, na ativação e em *Sobre*.
- Tags `v*` publicam o instalador na página *Releases* do GitHub.

## [0.20.1] — 2026-12-04

- **Volumetria hepática: Desfazer cálculo.** Ao lado de **Calcular**, volta à segmentação anterior ao último
  cálculo, com as correções feitas pelo pincel (e o `Ctrl+Z` delas), a faixa de densidade, a separação de órgãos, os
  limites e o ponto marcado de então. Guarda até 10 cálculos.

## [0.20.0] — 2026-12-04

- **MPR oblíquo em 3 planos** (`Ctrl+Shift+M`): arrastar uma linha de referência pelas alças gira os outros dois
  planos em torno da cruz, sem precisar do `Ctrl`.
- **Oblíquo orbital no quadro** (`Shift+B`): arrastar gira o plano em torno do centro do quadro (como uma câmera em
  órbita); `Shift` + arrastar gira no próprio plano. Saem os botões de inclinação (`Alt+setas`) e o oblíquo por linha.
- **Contador de vértebras** (`Shift+V`): rótulos C1–S1 por cliques sucessivos, vistos nos planos sagital/coronal e
  como "Nível" no axial; copiar a contagem.
- **Imagens-chave** (`Ctrl+K`) na coluna das medidas: miniaturas, copiar (uma ou grade), arrastar para fora, salvar.
- **Lesão:** pontas dos eixos ajustáveis; *Ajustar medida da lesão* (`Ctrl+Shift+L`) com borda, diâmetro máximo e
  **sinal de referência** (ajuste fino), remedindo e trocando a medida.
- **Qualquer medida** pode ser ajustada arrastando uma ponta.
- **Volumetria hepática:** pincel com alcance em mm nos cortes acima e abaixo.
- **Polígono e polilinha** com lados em leve curva (área e comprimento pela curva).
- **Duplo clique:** o layout fica só com aquele quadro, ajustado e centralizado, sem esconder painéis; de novo, volta
  o layout com cada quadro como estava.
- **Clique simples com o botão direito** abre o menu de séries também com o botão segurado e com ferramentas de
  medida de arrastar.
- Testes novos `vertebra_test` e casos novos em lesão, volumetria, interface e MPR.

## [0.19.0] — 2026-12-04

- **Protocolos de visualização** (*Protocolos › Protocolos de visualização...*): para cada tipo de exame
  (modalidade + termos da descrição/região), o layout e a série de cada quadro (termos da descrição e plano).
  Aplicados automaticamente ao abrir o exame, ou à mão em *Aplicar protocolo ao exame*; "Criar a partir da tela"
  grava o arranjo atual. Exemplos: RM de crânio, TC de abdome (fases), TC de tórax.
- **Polígono fechado** (`Y`: perímetro, área e estatística da região) e **polilinha** (`U`: comprimento total).
- **Cursor do mouse** conforme a ferramenta ativa.
- **Oblíquo no quadro** (`Shift+B`): arraste uma linha e o quadro mostra o plano que a contém; ajuste com
  `Alt+setas` (inclinar) e `Alt+PgUp/PgDn` (girar no plano), passo em graus na barra.
- **Duplo clique** deixa a série em tela inteira (sem lista, painéis e barras) e restaura.
- **Clique simples com o botão direito** abre a lista de séries para trocar a série do quadro.
- **Barra de ferramentas personalizável** (botões, ordem e separadores; botão direito na barra).
- **Girar** no Volume 3D (`R`): rotação contínua.
- **Ajuda › Sobre** com versão, data e créditos; **ícone** do programa no executável e na janela.
- Teste novo `protocol_test`.

## [0.18.1] — 2026-12-04

- **Registro de erros**: se o programa travar, uma mensagem indica o arquivo `erro.txt` (etapa e pilha de chamadas)
  em `%LOCALAPPDATA%\LaudoViewer\LaudoViewer`; avisos ficam em `log.txt` na mesma pasta.
- Se uma abertura falhar, a seguinte esquece a posição gravada da janela e das barras. Também à mão:
  `LaudoViewer.exe --redefinir-janela`.
- O build do Windows abre o executável empacotado de verdade (duas vezes e com um exame) antes de publicar.

## [0.18.0] — 2026-12-04

- **Medição automática de lesões** (`Shift+L`, ícone **Lesão**): um clique no centro da lesão segmenta em 3D e
  cria uma bidimensional no corte de maior diâmetro (eixo longo × curto perpendicular), com o contorno, o volume
  (mL), os três diâmetros ortogonais principais, a extensão craniocaudal e a densidade média.
- **Volumetria hepática por cortes-chave**: corrige-se só um corte a cada 10 mm (espaçamento ajustável), com
  navegação `Page Up`/`Page Down`; os intermediários são interpolados pela forma e o volume sai também por Cavalieri.
- **Barra de reconstrução** na segunda linha da barra de ferramentas: plano, modo e espessura (controle deslizante
  + campo) do quadro ativo. Atalhos `Shift+O/A/C/S` para plano original, axial, coronal e sagital sem abrir o MPR
  (podem ser trocados).
- **Janelamento no Volume 3D**: ferramenta Janela (`W`), arrasto com `Shift`/`Ctrl` e controles de nível e largura.
- **Duplo clique** maximiza a série (só ela na tela) e restaura, com qualquer ferramenta.
- **Leitura progressiva**: as imagens aparecem e as séries entram na lista enquanto o exame é lido (também .zip);
  progresso na barra de status, sem janela bloqueando.
- **Número de imagens** no canto de cada miniatura da lista de séries.
- **Ocultar dados** fica no início da barra, sempre visível.
- Teste novo `lesion_test`.

## [0.17.0] — 2026-12-03

- **Volumetria hepática** (`Ctrl+Shift+V`, *Reconstrução › Volumetria hepática (TC)*, ícone do fígado): um clique no
  parênquima segmenta o fígado em 3D. A faixa de densidade é sugerida pela vizinhança do ponto. A separação de órgãos
  vizinhos (coração, rim, baço, músculos) é ajustável em mm. Vasos e lesões internas podem ser incluídos, e dá para
  limitar topo e base. A máscara aparece em verde sobre os cortes e as reconstruções.
  - Correção com pincel (incluir/apagar, raio em mm, desfazer).
  - Plano de ressecção pela última linha de Distância, com o volume de cada lado.
  - Fígado remanescente futuro em % do volume total e do volume hepático padrão (Vauthey). A superfície corporal
    (Mosteller) usa o peso e a altura do DICOM.
  - "Copiar resultados" gera o texto para o laudo.
- **Volume 3D na placa de vídeo** (OpenGL 3.3): imagem idêntica à da CPU, na resolução cheia também durante o
  arrasto. Sem placa compatível (driver antigo, área de trabalho remota, máquina virtual), o programa usa todos os
  núcleos do processador automaticamente. O rodapé da janela 3D mostra qual foi usado. Opção em *Configurações*.
- **Ocultar dados do paciente** (`Ctrl+Shift+H`, ícone do olho): esconde nome, ID, nascimento e instituição na tela,
  na lista de séries e no título das janelas. Para aulas e capturas de tela.
- **Lista de séries**: a descrição fica acima da miniatura, que ocupa toda a largura do painel.
- Testes `liver_test` e comparação GPU × CPU em `mpr_test`. Nova dependência no Linux: `libgl-dev`.

## [0.16.0] — 2026-12-03

- **Lista de séries** mostra só a descrição da série (Series Description) ao lado da miniatura; número, modalidade e
  quantidade de imagens ficam na dica.
- **Ferramenta por botão do mouse**: clique direito num ícone da barra coloca a ferramenta no botão direito (selo
  azul "D"); menus para o botão direito e o do meio. Qualquer ferramenta, inclusive medidas, rolar e lupa. Gravado
  nas configurações e mostrado na barra de status.
- **Botão de reconstrução** na barra: plano (original, axial, coronal, sagital), modo (fino, média, MIP, MinIP) e
  espessura do quadro ativo.
- **Várias janelas** (`Ctrl+Shift+N`, *Visualizar › Nova janela*): para duas telas, com rolagem, janela/nível e
  zoom sincronizados entre as janelas.

## [0.15.0] — 2026-12-03

- **Layout em grade**: o botão de layout mostra uma grade de quadros; passar o mouse escolhe linhas × colunas
  (até 6 × 8) e clicar aplica. Os quadros novos recebem as séries do exame que ainda não estão na tela.
- Layouts rápidos 3 × 4 e 4 × 4 no menu.

## [0.14.0] — 2026-12-03

- **Barra de ferramentas com ícones** no lugar dos nomes (desenhados pelo programa, nítidos em qualquer escala de
  tela). A dica mostra o nome e o atalho; *Visualizar › Nomes sob os ícones da barra* mostra também os nomes.
  Botão de configurações na barra.
- **Ferramenta Rolar imagens** (`G`): arrastar com o botão esquerdo troca de corte, como a roda do mouse, e pode ser
  alternada com as outras ferramentas durante a leitura.
- **Atalhos personalizáveis** (*Arquivo › Atalhos de teclado*): qualquer ferramenta ou comando de menu, com busca,
  aviso de atalho repetido e "Restaurar padrões". Gravados nas configurações.
- Teste `interface_test`.

## [0.13.1] — 2026-12-03

- **Exames em .zip**: abrir arquivos (`Ctrl+Shift+O`), arrastar e soltar, linha de comando ou uma pasta que contenha
  .zip. Os arquivos são extraídos para uma pasta temporária, apagada ao fechar o programa. Ao importar para o banco,
  as imagens de um zip são sempre copiadas para a biblioteca. Zips protegidos por senha ou danificados geram aviso.
- Nova dependência: zlib (`zlib1g-dev` no Ubuntu, `zlib` no vcpkg).
- Teste `zip_test`.

## [0.13.0] — 2026-12-03

- **Subtração automática** do dinâmico (`Ctrl+Shift+S`): cada fase pós-contraste menos a primeira, em novas séries
  "SUB fase k − fase 1", com janela do zero ao realce máximo.
- **Mapas coloridos do dinâmico** (`Ctrl+Shift+D`), pixel a pixel e sobre a anatomia: pico de realce (%), wash-in
  (realce inicial, %), washout (variação tardia, %: vermelho = queda, azul = subida) e tipo de curva (I azul,
  II amarelo, III vermelho), com a mesma regra da curva da ROI. Fundo e pixels sem realce ficam transparentes;
  washout e tipo só onde o realce inicial é ≥ 50%. Legenda de cores no canto da imagem.
- A ROI e a sonda nos mapas ignoram os pixels sem valor.
- Testes novos em `mr_test`.

## [0.12.0] — 2026-12-03

- **Mapa ADC** (`Ctrl+Shift+A`): a partir das séries de difusão com 2 ou mais valores de b e os mesmos cortes, ajuste
  log-linear por pixel, fundo mascarado, janela usual do ADC. A ROI no mapa mostra a média em ×10⁻⁶ mm²/s.
- **Curva de realce** (`Ctrl+Shift+C`): a última elipse/retângulo da imagem é medida em todas as fases do dinâmico
  (ordenadas pelo horário de aquisição), com gráfico, tabela, realce inicial (lento/médio/rápido) e tipo de curva
  I (persistente), II (platô) ou III (washout). "Copiar para o laudo".
- Valor de b lido da tag padrão e das privadas de Siemens, GE e Philips; horário de aquisição e fase dinâmica.
- Séries com várias imagens por posição (difusão com vários b, dinâmico numa série só) são separadas em sub-séries
  ("DWI (b = 1000)", "DYN (fase 3)").
- Teste `mr_test`. O CI do Windows agora mostra o log quando um teste falha.

## [0.11.0] — 2026-12-03

- **3D: recorte**. "Remover mesa" (TC) apaga a mesa e o que estiver fora do corpo; "Corte frontal" remove a parte
  do volume mais próxima de quem olha, num plano paralelo à tela que acompanha a rotação; "Caixa de recorte" limita
  cada eixo (direita–esquerda, anterior–posterior, pés–cabeça).

## [0.10.0] — 2026-12-03

- **JPEG 2000** (sem perda e com perda), a compressão mais usada por PACS para arquivar: imagens monocromáticas
  com ou sem sinal, coloridas, multiframe (fragmentadas, com ou sem tabela de offsets) e com rescale. Decodificação
  com o OpenJPEG.
- O recebimento (C-STORE, C-GET e C-MOVE) passa a aceitar JPEG 2000, guardando o arquivo como chegou. Exames
  que antes chegavam incompletos agora chegam inteiros. HTJ2K é aceito quando o DCMTK instalado conhece a sintaxe.
- Nova dependência: OpenJPEG (`libopenjp2-7-dev` no Ubuntu, `openjpeg` no vcpkg).
- Teste `jpeg2000_test`.

## [0.9.0] — 2026-12-03

- **Volume 3D** (`Ctrl+R`): renderização de volume por ray casting próprio (sem VTK nem placa de vídeo), com
  iluminação de superfície. Presets Ossos, Vasos (angio TC), Pele, Tecidos moles, Realce (RM, PET) e MIP.
- Girar, zoom, mover, ajuste do limiar com `Shift` + arrastar, vistas padrão (`1`–`6`) com letras de orientação, e
  "Salvar imagem" em PNG. Imagem em resolução reduzida durante o arrasto.
- Linha de comando: `--3d <preset>` e `--vista A|P|D|E|S|I`.
- Testes do 3D no `mpr_test` (grade, projeção das vistas, presets, limiar, janela).

## [0.8.0] — 2026-12-03

- **Enhanced CT/MR** (multiframe moderno, um arquivo com todos os cortes): posição, orientação, espaçamento,
  espessura, rescale e janela de cada quadro lidos dos functional groups. Medidas em mm, HU, linhas de referência,
  sincronismo e MPR funcionam como numa série comum.
- Fases dinâmicas, valores de b (difusão), ecos e pilhas em outra orientação no mesmo arquivo viram séries
  separadas na lista (ex.: "Abdome dinâmico (fase 2)", "DWI (b = 1000)").
- Rescale diferente em cada quadro (comum em RM e PET) aplicado corretamente.
- Teste `enhanced_test` com Enhanced CT sintético de 2 fases.

## [0.7.0] — 2026-12-03

- **MPR oblíquo**: com a cruz (`J`), `Ctrl` + arrastar em volta do ponto gira os outros dois planos em torno dele.
  Repetindo em outro plano, faz oblíquo duplo. MIP/MinIP e espessura funcionam nos planos oblíquos.
- Linhas coloridas de interseção entre os planos do MPR, atravessando a imagem, no lugar da cruz pequena.
- `Alt+0`: restaura axial, coronal e sagital.

## [0.6.0] — 2026-12-03

Reconstrução multiplanar.

- **MPR** (`Ctrl+M`): axial, coronal e sagital da série ativa, lado a lado, com sincronismo e linhas de referência.
- **Cruz** (`J`): clicar ou arrastar num plano leva os outros ao mesmo ponto, com marca verde.
- **MIP, MinIP e média** com espessura ajustável (`Alt+1`–`Alt+4`, `[` `]`), em qualquer plano reconstruído ou na
  própria série adquirida.
- Reconstrução própria (sem VTK), em coordenadas do paciente: funciona com espaçamento irregular entre cortes e
  corrige a inclinação do gantry. As imagens reconstruídas entram no cache e aceitam medidas, ROIs e janela.
- As reconstruções aparecem na lista de séries e podem ser arrastadas para qualquer viewport.
- Linha de comando: `--mpr` e `--mip <mm>`.
- Teste `mpr_test` com volume sintético (esfera, pontos fora do plano, corte faltando, gantry inclinado).

## [0.5.0] — 2026-12-03

- **Enviar ao PACS** (C-STORE): botão no Banco de exames, com escolha do destino e progresso. Se o destino não
  aceitar a compressão sem perda, a imagem é descomprimida no envio.
- **Gravar CD/pendrive**: pasta `DICOM` com nomes no padrão (até 8 caracteres), `DICOMDIR`, e opcionalmente uma
  cópia do visualizador com o atalho `ABRIR EXAMES.bat`. Avisa quando não cabe num CD de 700 MB.
- **Exame anterior automático**: ao abrir um exame, o LaudoViewer procura no primeiro PACS da lista o exame
  anterior do mesmo paciente (preferindo a mesma modalidade), baixa se ainda não estiver no banco e o abre em
  segundo plano. Basta pressionar `K` para comparar. Opção em Configurações › Banco e rede.
- Linha de comando: `--sem-banco` (usado pelo visualizador gravado no CD, para não criar biblioteca no computador
  de quem recebe o disco).

## [0.4.0] — 2026-12-03

Banco de exames e rede DICOM.

- **Banco de exames** (`Ctrl+B`): exames deste computador em SQLite, com busca por nome (sem diferenciar acentos
  e maiúsculas), ID, período, modalidade, descrição e nº de acesso. Duplo clique abre o exame.
- **Importar pasta/CD** (`Ctrl+I`, botão "Importar CD/DVD"): copia para a biblioteca organizada em
  `Paciente/AAAAMMDD_xxxx/Snnnn/`, sem duplicar. Também é possível só referenciar os arquivos no lugar.
- **Exportar anonimizado**: remove nome, ID, nascimento (guarda a idade), instituição, médicos, nº de acesso e tags
  privadas, com novos UIDs consistentes. Aviso para US e capturas de tela, que podem ter o nome gravado na imagem.
- **Recebimento DICOM** (C-STORE SCP + C-ECHO): o PACS ou a modalidade envia direto para o LaudoViewer. Aceita
  sem compressão, JPEG, JPEG-LS e RLE. Indicador na barra de status.
- **Consultar PACS** (`Ctrl+Shift+F`): C-FIND com os mesmos filtros, coluna "Neste computador", e baixar por
  C-MOVE (liga o recebimento sozinho) ou C-GET (não exige cadastrar a estação no PACS). Mensagem clara quando o
  PACS não conhece o destino.
- Configurações › **Banco e rede**: pasta da biblioteca, AE Title, porta, ligar ao abrir, estações remotas com
  teste de conexão.
- Linha de comando: `--biblioteca`, `--banco` e `--importar`.
- Teste `library_test`, com o mini-PACS `dcmqrscp` do DCMTK para testar consulta e download de verdade.

## [0.3.0] — 2026-12-03

- Medida **bidimensional** (`Q`): eixo maior e eixo menor perpendicular (perpendicularidade em mm, mesmo com
  pixel não quadrado).
- Painel **Medidas**: lista da sessão, ir para a imagem com duplo clique, **volume por elipsoide** (3 últimos
  diâmetros ou os selecionados) e **copiar para o laudo**.
- **Lupa** (`L`): ampliação circular sob o cursor; a roda ajusta de 1,5× a 8×.
- **Sincronizar janela/nível** entre séries da mesma modalidade (ligado por padrão) e **zoom/posição**
  (espelhado entre mama direita e esquerda).
- **Configurações** (`Ctrl+,`): presets de janela de TC editáveis, memória do cache, lupa, protocolo automático
  de mamografia, sincronismos, interpolação e textos sobre a imagem (`O`).
- Teste `features_test`. O build Windows agora passa no GitHub Actions e gera o executável.

## [0.2.0] — 2026-12-03

Hanging protocols e comparação com exame anterior.

- Mamografia: protocolo de 4 incidências aplicado automaticamente, com mamas costas com costas (paredes
  torácicas no centro), espelhamento por PatientOrientation ou pela distribuição de tecido, e escolha da
  incidência repetida mais recente. Lateralidade/incidência também são reconhecidas pela descrição (ex.: "R MLO").
- Mamografia atual × anterior: páginas CC e MLO (tecla `N`).
- Comparar com exame anterior (`K`) para TC/RM/RX: encontra o exame anterior do mesmo paciente, escolhe a série
  correspondente e sincroniza a rolagem por deslocamento, mesmo sem referência espacial comum.
- Abrir o exame anterior depois do atual não troca o que está na tela.
- Legendas ATUAL/ANTERIOR nos viewports. A régua passa para o lado livre nas imagens encostadas à direita.
- Linha de comando: `--compare` e `--page n`.
- Testes de hanging protocol (`hanging_test`) e exames anteriores no gerador de dados sintéticos.

## [0.1.0] — 2026-12-03

Primeira versão: visualizador 2D.

- Abertura de pastas, CD/DVD e arquivos, com indexação em segundo plano e remoção de duplicatas.
- Decodificação sem compressão, JPEG, JPEG-LS e RLE. MONOCHROME1, cor e multiframe.
- Viewports com layouts de 1×1 a 3×3, cine, sincronização de rolagem e linhas de referência.
- Janela/nível, presets de TC, inverter, girar e espelhar.
- Medidas: distância, ângulo, Cobb, ROI elíptica e retangular, sonda e seta.
- Calibração por PixelSpacing, ImagerPixelSpacing e regiões de US.
- Visualizador de tags, exportação e cópia de imagem.
- Teste automatizado, gerador de exames sintéticos e build automático para Windows.
