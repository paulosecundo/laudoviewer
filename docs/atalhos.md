# Mouse e atalhos

No programa, a tecla `F1` mostra este resumo.

## Mouse

| Ação | Resultado |
|---|---|
| Botão esquerdo | ferramenta ativa (padrão: janela/nível) |
| Shift + arrastar com o esquerdo | zoom em qualquer ferramenta (padrão; trocável em *Ferramentas › Shift + arrastar*) |
| Ctrl + arrastar com o esquerdo | mover (pan) em qualquer ferramenta (padrão; trocável em *Ferramentas › Ctrl + arrastar*). Na cruz do MPR e no contador de vértebras o Ctrl mantém a função própria |
| Clique numa medida (com janela, mover, zoom ou rolar) | seleciona a medida (fica verde); `Esc` tira a seleção |
| Botão do meio | mover (pan), ou a ferramenta escolhida |
| Botão direito | zoom, ou a ferramenta escolhida |
| Roda | rolar cortes |
| Ctrl + roda | zoom |
| Duplo clique | o layout fica só com aquele quadro, a imagem ajustada e centralizada; de novo, volta o layout anterior com cada quadro como estava (com qualquer ferramenta) |
| Clique simples com o direito | menu com as séries do exame para trocar a série do quadro (sem arrastar; vale com zoom, mover, janela, distância... no botão direito) |
| Arrastar a ponta de uma medida | ajusta a medida (na bidimensional o eixo curto continua perpendicular) |
| Arrastar as bolinhas da elipse/retângulo | as das bordas mudam a largura ou a altura; a do centro move a medida inteira |
| Arrastar o meio de uma distância | move a régua inteira, sem mudar o comprimento |
| Shift durante o desenho da elipse/retângulo | círculo perfeito / quadrado (mesma medida em mm; o texto mostra "Ø"). Comece a arrastar e então segure Shift |
| Shift ao arrastar uma borda da elipse | vira círculo em torno do mesmo centro |
| Arrastar série da lista | abrir no viewport onde soltar |

O cursor do mouse muda conforme a ferramenta ativa (cruz com um pequeno ícone da ferramenta).

Na janela/nível, arrastar na horizontal muda a largura (WW) e na vertical muda o nível (WL).

**Ferramenta de cada botão:** o botão esquerdo usa a ferramenta escolhida na barra (ou pela tecla). Para o botão
direito, **clique com o botão direito no ícone** da ferramenta na barra: ela ganha um selo azul "D". Também dá para
escolher em *Ferramentas › Botão direito do mouse* e *Botão do meio do mouse* (esses itens aceitam atalho em
*Arquivo › Atalhos de teclado*). A barra de status mostra a ferramenta de cada botão. A escolha fica gravada.
Exemplos: esquerdo = distância e direito = janela/nível; esquerdo = janela/nível e direito = rolar imagens.
Do mesmo jeito, *Ferramentas › Shift + arrastar* e *Ctrl + arrastar* escolhem o que essas teclas fazem com o
botão esquerdo (janela/nível, mover, zoom ou rolar; padrão zoom e mover).

**Copiar e colar medidas:** a medida recém-desenhada, ou a clicada, fica selecionada (verde). `Ctrl+C` copia a
selecionada; vá para outra imagem (outro corte, outra fase, outro quadro ou outra série) e `Ctrl+V` cola. No mesmo
exame e no mesmo plano a medida cai na mesma posição do paciente (por exemplo, a mesma ROI em todas as fases do
dinâmico); em outro plano ou exame ela mantém o tamanho em mm, na mesma posição relativa da imagem. Colar na própria
imagem desloca um pouco a cópia. Vale para todas as medidas, inclusive elipse, polígono fechado e ROI à mão livre. O
texto da medida é copiado em **Copiar para o laudo**, no painel de medidas.

**Copiar a imagem para outro programa:** `Ctrl+C` copia sempre a imagem do quadro ativo (inclusive reconstruções e MPR),
com medidas e textos, para colar com `Ctrl+V` no Word, e-mail, WhatsApp, PowerPoint etc., sem salvar arquivo. A imagem sai
em resolução maior que a da tela, sem a borda laranja do quadro nem o destaque verde da seleção. Na janela 3D, use
`Ctrl+C` ou o botão **Copiar**. O nome e os demais dados do paciente vão junto se estiverem visíveis: `Ctrl+Shift+H` os
oculta antes de copiar.

## Duas telas

*Visualizar › Nova janela (segunda tela)* (`Ctrl+Shift+N`) abre outra janela com os mesmos exames, já na outra tela
quando houver duas. Cada janela tem seu layout e suas séries; com a sincronização ligada, a rolagem, a janela/nível
e o zoom/posição acompanham entre todas as janelas, como entre quadros da mesma janela. Ligar ou desligar a
sincronização numa janela vale para todas. Fechar a janela principal fecha as extras. O banco de exames e o PACS
ficam na janela principal. O botão **Janela** da barra faz o mesmo.

## Ferramentas

As teclas abaixo são as padrão. Em **Arquivo › Atalhos de teclado** dá para trocar o atalho de qualquer ferramenta ou
comando de menu (clique no atalho e pressione a nova tecla; ✕ deixa sem atalho; "Restaurar padrões" volta ao
original). Atalhos repetidos não são aceitos. A barra mostra só ícones; passe o mouse para ver o nome e o atalho, ou
ligue **Visualizar › Nomes sob os ícones da barra**.

| Tecla | Ferramenta | Como usar |
|---|---|---|
| `W` | Janela/nível | arrastar |
| `R` | Rolar imagens | arrastar para baixo avança, para cima volta (a altura da imagem percorre a série; séries curtas, mais devagar) |
| `P` | Mover | arrastar |
| `Z` | Zoom | arrastar para cima/baixo |
| `D` | Distância | arrastar; ou clicar no 1º ponto e clicar no 2º, no mesmo corte ou **em outro corte** (distância 3D, abaixo) |
| `A` | Ângulo | 3 cliques (vértice no 2º) |
| `C` | Ângulo de Cobb | 4 cliques (duas linhas) |
| `E` | ROI elíptica | arrastar: área, média, DP, mín/máx |
| `B` | ROI retangular | arrastar |
| `X` | Sonda de pixel | clique: fixa o valor |
| `S` | Seta | arrastar (a ponta fica onde começou) |
| `Shift+T` | Texto | clique e escreva o texto; arrastando, cria uma seta com o texto na ponta de onde soltou. Arrastar um texto pronto o move; texto vazio cancela |
| `Q` | Bidimensional | arrastar o eixo maior; depois arrastar o eixo menor (fica perpendicular automaticamente) |
| `Y` | Polígono fechado | clicar os vértices; termina clicando no 1º ponto, com duplo clique ou `Enter`: perímetro, área, média, DP, mín/máx. Os lados fazem uma leve curva (a área e o perímetro seguem a curva) |
| `Shift+F` | ROI à mão livre | arrastar contornando a área; ao soltar o contorno fecha: área, perímetro, média, DP, mín/máx. Arrastar o centro move o contorno |
| `U` | Polilinha (polígono aberto) | clicar os pontos; termina com duplo clique, `Enter` ou outro botão: comprimento total, pela linha curva |
| `Shift+V` | Contador de vértebras | cada clique marca a vértebra seguinte (veja abaixo) |
| `L` | Lupa | segurar o botão esquerdo; a roda muda a ampliação |
| `J` | Cruz (MPR) | clicar ou arrastar: os outros planos vão para o ponto |
| `Shift+L` | Lesão automática | clique no centro da lesão |
| `Del` | Apagar a medida sob o cursor | |
| `Ctrl+Del` | Apagar todas as medidas da imagem | |
| `Esc` | Cancelar medida em andamento | |

**Quadro de texto das medidas:** arraste o quadro com os valores para onde não atrapalhe (uma linha tracejada liga
o quadro à medida); duplo clique no quadro o devolve ao lugar padrão. A posição fica gravada com a medida.

**Barra em abas:** os botões ficam em abas (padrão):

- **Início:** abrir, banco de exames, PACS, ocultar dados do paciente, fechar exame, layout, nova janela, janela/nível,
  janelas de TC, rolar, mover, zoom, girar 90° (horário e anti-horário), espelhar (horizontal e vertical), restaurar
  visualização, sincronizar janela/nível, rolagem e zoom/posição, configurações;
- **Medidas:** distância, ângulo, Cobb, elipse, retângulo, polígono, polilinha, seta, lupa, cruz (MPR), vértebras,
  texto, mão livre, tags DICOM;
- **Avançadas:** exame anterior, MPR, volume 3D, volumetria de órgãos, lesão automática, imagem-chave;
- **Reconstrução:** plano (original, axial, coronal, sagital, oblíquo), fino / média / MIP / MinIP e espessura do
  quadro ativo.

Todos os comandos dos menus têm ícone e podem ir para qualquer aba (medidas guiadas, calculadoras, laudo, alinhar
crânio, sonda, bidimensional...). A aba escolhida fica gravada. Os atalhos de teclado dos botões funcionam com qualquer aba aberta e com a barra oculta.

| Tecla | Painel |
|---|---|
| `F8` | ocultar / mostrar a **barra de ferramentas** (abas) |
| `F9` | ocultar / mostrar **Estudos e séries** |
| `Ctrl+F` | **pesquisar séries** na lista (abre o painel, se estiver oculto) |
| `Shift+F9` | ocultar / mostrar **Medidas e imagens-chave** |

Os três também estão em *Visualizar* e no fim do menu *Janela* da barra superior (seção **Painéis**).

**Barra personalizável:** clique com o botão direito numa aba ou numa área vazia da barra (ou *Visualizar ›
Personalizar barra de ferramentas*) para escolher quais botões aparecem, a ordem, os separadores e as abas: **Nova
aba...** começa uma aba (tudo o que vem abaixo dela, até a próxima, fica nela); duplo clique numa aba a renomeia.
"Restaurar padrão" volta à barra original. A escolha fica gravada; uma barra personalizada em versões anteriores
vira a aba "Barra", e a reconstrução ganha a aba dela.

**Distância em 3D (`D`):** clique no 1º ponto (sem arrastar), role as imagens até o corte do 2º e clique. O valor muda ao
vivo enquanto você rola e sai como "45,3 mm (3D)". No painel, a medida indica os dois cortes ("S2 Im 10→22").

- A linha fica **tracejada** e aparece em todos os cortes da série entre os dois pontos; o ponto cheio mostra onde ela
  cruza o corte.
- `Esc`, clique direito ou trocar de quadro desiste do 1º ponto. O clique que só ativa outro quadro não começa a medida.
  Vale com a Distância no botão esquerdo (no direito, o clique simples abre a lista de séries).
- O ponto final pode ser ajustado arrastando, no corte em que foi clicado. `Del` apaga em qualquer corte por onde ela passa.
- Vale para TC, RM e reconstruções (MPR). Precisa da posição dos cortes no DICOM; sem ela (US, radiografias), a distância
  por cliques funciona só na mesma imagem.

## Layout

O botão de layout (grade na barra) abre uma grade de quadros: passe o mouse para escolher quantas linhas e colunas
(até 6 × 8) e clique. Os quadros novos recebem automaticamente as séries do exame que ainda não estão na tela, na
ordem da lista; os que sobrarem ficam vazios para arrastar séries. Abaixo da grade há os layouts mais usados, que
também podem receber atalho em *Arquivo › Atalhos de teclado*. `F` ou duplo clique maximiza um quadro.

**Distribuição gravada por exame:** ao fechar o exame (ou o programa) ou abrir outro, ficam gravadas a grade, a
série e a imagem de cada quadro, as reconstruções (plano, inclusive oblíquo, modo e espessura) e os quadros vazios.
Reabrindo o mesmo exame, tudo volta como estava, conforme as séries são lidas. Um quadro que mostrava o exame anterior
volta a mostrá-lo quando esse exame também for aberto. Mapas calculados (ADC, MPR curvo...) precisam ser refeitos:
o quadro deles recebe outra série. Janela, zoom e rotação voltam ao padrão. O próximo exame abre na última grade usada.

**Salvar a tela como protocolo de visualização:** `Ctrl+Alt+L` (*Layout › Salvar layout atual como protocolo...* ou
*Protocolos › Salvar a tela como protocolo...*). Monte a tela num exame (grade, série de cada quadro, reconstruções
coronal/sagital com espessura e MIP, janela de cada quadro) e salve com um nome. O diálogo mostra o que será guardado
em cada quadro e permite ajustar:

- **Modalidade** e **Tipo de exame**: palavras-chave tiradas da descrição do estudo (ex.: "RM DO CRÂNIO S/ CONTRASTE"
  → `cranio`). Basta uma aparecer na descrição do estudo, na região ou nas séries de outro exame para ele ser do
  mesmo tipo. Acrescente sinônimos com `;` (ex.: `cranio;encefalo`).
- **Aplicar sozinho ao abrir exames do mesmo tipo**: com *Protocolos › Aplicar automaticamente ao abrir o exame*
  ligado, o protocolo é aplicado ao abrir um exame parecido (em empate, vale o protocolo mais recente). Também vale
  para TC com uma série só quando o protocolo tem reconstruções (ex.: axial + coronal + sagital).
- **Guardar a janela ajustada de cada quadro**: ligado na TC (unidades Hounsfield fixas, ex.: pulmão num quadro e
  mediastino no outro); na RM a janela muda de exame para exame, por isso vem desligado.

Em outro exame, cada quadro recebe a série de descrição igual ou **parecida** e do mesmo plano: "AX T2 FSE 4mm" acha
"T2 TSE TRA" e "T1 pós Gd" acha "T1 SE TRA POS GD". O plano, a espessura e os números não contam, e as palavras que
definem a sequência ou a fase (T1, T2, FLAIR, DWI, ADC, pós, arterial, portal, pulmão...) pesam mais, para T1 e T2
não se confundirem. As reconstruções são refeitas na série equivalente; a mesma série em dois quadros (ex.: janelas
diferentes) se repete no outro exame. Os protocolos salvos ficam em *Layout › Layouts salvos* e em
*Protocolos › Aplicar protocolo ao exame*. *Protocolos de visualização...* edita os termos; a coluna
*Reconstrução / janela* mostra o que foi gravado pela tela.

**Trocar dois quadros de lugar:** aproxime o mouse do **canto superior esquerdo** do quadro. O cursor vira duas setas e aparece
o botão de troca. Arraste dali até o outro quadro e solte.

- Corte, zoom, janela, medidas e legenda vão junto. `Esc`, ou soltar fora de outro quadro, desiste.
- Vale também com um quadro vazio e com um quadro da segunda janela. Os da janela do MPR só trocam entre si.
- No canto, `Shift` ou `Ctrl` + arrastar mantêm as funções normais. Com um quadro só na tela, a troca não aparece.

## Imagem

| Tecla | Ação |
|---|---|
| `0` | janela original do DICOM |
| `1`–`9` | presets de TC: cérebro (80/40), AVC (40/40), partes moles (400/40), pulmão (1500/−600), mediastino (350/50), osso (2000/500), fígado (160/60), angio (600/150), temporal (4000/700) |
| `I` | inverter |
| `Shift+R` | restaurar zoom, posição, rotação e janela (volta à orientação padrão automática) |
| `H` / `V` | espelhar horizontal / vertical |
| `.` / `,` | girar 90° horário / anti-horário |
| `↑` `↓` `PgUp` `PgDn` `Home` `End` | navegar nos cortes |
| `Espaço` | cine play/pausa |
| `+` / `-` | velocidade do cine |

## Protocolos

| Tecla | Ação |
|---|---|
| `M` | Mamografia: 4 incidências (RCC, LCC, RMLO, LMLO costas com costas) |
| `K` | Comparar com exame anterior do mesmo paciente |
| `N` / `Shift+N` | próxima / página anterior do protocolo (ex.: CC atual × anterior, MLO atual × anterior) |

**Protocolos de visualização** (*Protocolos › Protocolos de visualização...*): para cada tipo de exame
(modalidade + termos na descrição do estudo ou na região, ex.: "cranio;encefalo"), o layout e a série de cada
quadro (termos na descrição da série, ex.: "flair" ou "dwi;difus", e o plano: axial, coronal ou sagital). Com
**Protocolos › Aplicar automaticamente ao abrir o exame** ligado, ao abrir um exame com duas séries ou mais o protocolo que
melhor combina é aplicado: o layout muda e as séries vão para os quadros. Quadros sem série encontrada recebem as
demais séries do exame (localizadores por último), a menos que essa opção esteja desmarcada no protocolo.
**Criar a partir da tela** grava o layout atual, as séries, as reconstruções e (na TC) as janelas de cada quadro como novo protocolo (o mesmo que `Ctrl+Alt+L`). Vêm exemplos de RM de
crânio, TC de abdome (fases) e TC de tórax, que podem ser editados ou apagados. *Aplicar protocolo ao exame* aplica
qualquer um à mão.

Ao abrir só mamografia, o protocolo de 4 incidências é aplicado automaticamente. Se o exame anterior da mesma
paciente também estiver aberto, as páginas 2 e 3 mostram CC e MLO lado a lado com o anterior.

**Rótulo ATUAL / ANTERIOR em cada quadro:** no topo de toda imagem aparece de qual exame ela é, entre os abertos do
mesmo paciente: **ATUAL** (data mais recente, ou a do dia) em laranja e **ANTERIOR 1**, **ANTERIOR 2**,
**ANTERIOR 3**... (do mais novo para o mais antigo) em azul, seguidos da data ("ANTERIOR 1 · 05/06/2026"). Exames do
mesmo dia têm o mesmo rótulo. A numeração se refaz ao abrir ou fechar exames. Liga e desliga em *Visualizar ›
Rótulo ATUAL / ANTERIOR nos quadros* (fica gravado).

**Nome da série em cada quadro:** aparece embaixo, no centro, em destaque e com letra um pouco maior que a do rótulo ATUAL /
ANTERIOR. Em quadros estreitos ele sobe para não cobrir os outros textos, e nomes compridos são abreviados no meio. Liga e
desliga em *Visualizar › Nome da série nos quadros* (fica gravado).

**TAGS DICOM nos cantos da imagem (*Configurações*, `Ctrl+,`, aba *Textos na imagem*):** escolha quais TAGS aparecem, em que
canto, com que rótulo e em que ordem. O padrão mostra TR e TE embaixo à esquerda, e a hora da série e o espaçamento entre
cortes em cima à direita.

- Para acrescentar, digite parte do nome em português ou inglês ("eco", "FlipAngle") ou o número (`0018,0080`). A lista traz
  as mais usadas e as outras que existem na imagem do quadro ativo; a coluna *Neste exame* mostra o valor.
- Só aparece a TAG que o arquivo tiver. Reconstruções (MPR, MIP) não mostram TAGS. Em quadros baixos, as do fim saem primeiro.
- Com os dados do paciente ocultos (`Ctrl+Shift+H`), as TAGS que identificam pessoas ou a instituição somem também.
- Na mesma aba dá para desligar os textos do próprio programa (nome, ID, zoom, matriz...).

Na comparação de TC/RM (`K`), o anterior abre na série mais parecida (mesmo plano, descrição e região), com a
data e o intervalo na legenda ("ANTERIOR 1 · 05/06/2026 (há 6 meses)"):

- **Anterior na biblioteca:** se nenhum anterior estiver aberto, o mais recente do mesmo paciente (pelo ID) que estiver
  no banco de exames é aberto sozinho e comparado.
- **Escolher o anterior:** *Protocolos › Comparar com...* lista os exames anteriores do paciente (abertos e da
  biblioteca), com data, modalidade, descrição e intervalo.
- **Alinhamento pela anatomia:** os cortes do anterior são encaixados nos do atual pelo perfil do corpo (e dos ossos,
  na TC) ao longo do exame, mesmo com espessuras e extensões diferentes. Ao rolar um, o outro acompanha.
- `Ctrl+Alt+K` **alinha à mão:** desliga o vínculo; role o anterior até a mesma anatomia e pressione de novo.

| Tecla | Ação |
|---|---|
| `Ctrl+Alt+K` | alinhar o anterior à mão (desliga/religa o vínculo) |

## Reconstrução (MPR e MIP)

A aba **Reconstrução** da barra de ferramentas age sobre o quadro ativo, sem abrir o MPR:

- **Plano:** original (aquisição), axial, coronal ou sagital: `Shift+O`, `Shift+A`, `Shift+C`, `Shift+S`;
- **Modo:** fino, média (average), MIP ou MinIP;
- **Espessura:** controle deslizante de 0 a 60 mm com o campo ao lado (setas e roda passam por 1, 2, 3, 5, 8, 10,
  15, 20, 30, 40, 60 mm; dá para digitar outro valor). Zero é o corte fino.

Os botões mostram o estado atual do quadro. Escolher um modo num corte fino usa 10 mm; escolher uma espessura num
corte fino usa o último modo escolhido (MIP no início). "Original" num corte fino volta à série adquirida. Os
atalhos de plano podem ser trocados em *Arquivo › Atalhos de teclado*.

| Tecla | Ação |
|---|---|
| `Shift+A` / `Shift+C` / `Shift+S` | o quadro ativo vira axial / coronal / sagital (sem abrir o MPR) |
| `Shift+O` | volta ao plano original (aquisição) |
| `Ctrl+M` | MPR da série ativa: axial, coronal e sagital lado a lado, com a cruz ligada, numa **janela separada** (vai para a outra tela, se houver; desligue em *Configurações › MPR em janela separada* para abrir na própria janela) |
| `Shift+X` | oculta / mostra as linhas de referência e os eixos (cruz) do MPR (*Visualizar › Linhas de referência e eixos do MPR*). Os outros quadros mostram só a linha da imagem em análise (quadro ativo, linha laranja tracejada) |
| `Ctrl+Shift+M` | MPR oblíquo em 3 planos (o mesmo MPR, pelo ícone de órbita): arraste as linhas coloridas para girar |
| `J` | cruz: clique num plano e os outros mostram o mesmo ponto |
| arrastar uma linha colorida (cruz) | MPR oblíquo: gira os outros dois planos em torno da cruz (ex.: alinhar ao eixo de um vaso, do hipocampo, do canal auditivo); `Ctrl` + arrastar em qualquer lugar também |
| `Alt+0` | restaura axial, coronal e sagital |
| `Alt+1` | corte fino |
| `Alt+2` | MIP (máxima intensidade): vasos, nódulos pulmonares, calcificações |
| `Alt+3` | MinIP (mínima intensidade): vias aéreas, enfisema |
| `Alt+4` | média na espessura (reduz ruído) |

A rolagem com espessura reaproveita os cortes finos já calculados, por isso fica fluida mesmo com espessuras grandes.
| `]` / `[` | aumenta / diminui a espessura (1, 2, 3, 5, 8, 10, 15, 20, 30, 40, 60 mm) |

Funciona em qualquer viewport: numa série original (ex.: TC de tórax axial), `]` já faz um MIP no próprio plano de
aquisição, ótimo para procurar nódulos. Medidas, janela, ROIs com HU e linhas de referência funcionam nos planos
reconstruídos. Exige cortes paralelos de mesmo tamanho (TC/RM); séries com fases misturadas são recusadas com aviso,
e a inclinação do gantry é corrigida.

Cada plano do MPR tem uma cor, e a linha dessa cor nos outros planos mostra onde ele corta. **MPR oblíquo em 3
planos:** com a cruz (`J`), arraste uma linha colorida longe do centro (as bolinhas nas linhas são as alças; o cursor
vira uma mão): a linha acompanha o mouse e os outros dois planos giram junto, em torno da cruz. Clicar perto do centro
continua movendo a cruz. Repetindo em outro plano, obtém-se um oblíquo duplo. `Alt+0` restaura os três planos.

**Pivotar o plano no quadro (swivel, sem abrir o MPR):** `Shift+B` (ícone *Pivotar* na aba Reconstrução). Clique
com o botão esquerdo no ponto que deve ficar fixo (por exemplo, a origem de um vaso ou o centro de uma lesão): aparece
um alvo laranja marcado "pivô". Arrastando sem soltar, o plano gira em torno desse ponto, que continua parado na tela:
na horizontal, em torno do eixo vertical que passa pelo pivô; na vertical, em torno do eixo horizontal. `Shift` +
arrastar gira no próprio plano. O giro é contínuo em qualquer ângulo: passando de 45° ou 90° a imagem não troca de
plano nem vira sozinha. Um novo clique escolhe outro pivô. A roda continua rolando os cortes (paralelos ao
plano girado). Botão direito ou `Shift+B` de novo encerra; `Shift+O` volta ao plano original e `Shift+A/C/S` aos
planos padrão.

### Alinhar TC de crânio

`Ctrl+Alt+A` (*Reconstrução › Alinhar TC de crânio*; botão **Alinhar**). Com uma TC de crânio volumétrica no quadro
ativo, o programa procura o **plano médio sagital** pela simetria entre os lados (corrige a rotação no plano axial e a
inclinação lateral) e a **inclinação anteroposterior** pelo eixo maior do conteúdo intracraniano, próximo da linha
CA-CP. O alinhamento é feito **no próprio quadro**, sem abrir o MPR nem mudar o layout: o axial vira axial alinhado, no
mesmo nível, com a mesma janela e espessura (com um coronal ou sagital no quadro, alinha esse plano). Os outros quadros
não mudam; para alinhar outro, clique nele e repita. A barra de status mostra os ângulos corrigidos e a simetria
encontrada. `Shift+O` volta ao original e *Pivotar* (`Shift+B`) faz o ajuste fino à mão. Em crânios
muito assimétricos (cirurgia, grande lesão) o resultado pode precisar de correção manual.

## RM: difusão e dinâmico

| Tecla | Ação |
|---|---|
| `Ctrl+Shift+A` | **mapa ADC** da difusão aberta |
| `Ctrl+Shift+C` | **curva de realce** da ROI selecionada (ou da última) da imagem: elipse, retângulo, polígono fechado ou mão livre, em todas as fases do dinâmico |
| `Ctrl+Shift+S` | **subtração automática**: cada fase do dinâmico menos a primeira |
| `Ctrl+Alt+S` | **subtração manual** com correção de movimento: escolher as duas séries e ajustar corte a corte (veja abaixo) |
| `Ctrl+Shift+D` | **mapas coloridos** do dinâmico: pico, wash-in, washout e tipo de curva |
| `Ctrl+F5` | **separar sequências** agrupadas na série do quadro ativo (veja abaixo) |

**Separar sequências (`Ctrl+F5`, *Reconstrução › Separar sequências da série*):** quando várias sequências vêm
numa série só (difusão com vários valores de b, em fase / fora de fase, Dixon água/gordura, multieco, dinâmico,
localizador em 3 planos), cada uma vira uma série própria, entra na lista logo depois da original e abre num quadro
**acrescentado ao layout aberto**: os quadros vazios são usados primeiro e depois a grade cresce (ex.: 1 quadro + 2
sequências → 2 × 2), sem mexer nos quadros que já estavam na tela. O critério é escolhido sozinho, nesta ordem:
plano de cada imagem, valor de b, tipo de imagem (em fase, fora de fase, água, gordura, ADC...), TE, fase dinâmica e,
por último, a ordem das imagens na mesma posição (pelo horário). Para escolher outro, use *Reconstrução › Separar
sequências por* (mostra só os critérios que separam a série, com o número de séries). Separar de novo reaproveita as
mesmas séries. Nada é gravado: são as mesmas imagens, organizadas de outro jeito.

**Mapa ADC:** abra qualquer série da difusão (b 0, b 1000...). O programa procura no exame as séries com os outros
valores de b e os mesmos cortes, faz o ajuste por pixel com todos os valores de b e acrescenta "Mapa ADC" à lista de
séries. A elipse no mapa mostra a média em ×10⁻⁶ mm²/s (ex.: 800 = 0,8 × 10⁻³ mm²/s). O fundo (sinal muito baixo no
menor b) fica em zero. Difusões gravadas numa série só, com os valores de b misturados, são separadas
automaticamente em "DWI (b = 0)", "DWI (b = 1000)"... (com o mesmo número de imagens por posição; senão, use
`Ctrl+F5`). Em fase / fora de fase gravadas juntas recebem esses nomes. O valor de b vem da tag padrão ou das tags próprias de Siemens,
GE e Philips.

**Curva de realce:** numa fase do dinâmico, desenhe uma ROI na lesão (elipse, retângulo, polígono fechado ou ROI à
mão livre, que acompanha melhor o contorno de lesões irregulares) e pressione `Ctrl+Shift+C`. Com várias ROIs na
imagem, vale a selecionada (clique nela com a ferramenta janela; fica verde) ou, se nenhuma estiver selecionada, a
última desenhada. A mesma região é medida em todas as fases (séries com os mesmos cortes, em ordem de horário;
subtrações e MIP ficam de fora). A janela mostra o gráfico, a tabela por fase e a classificação de Kuhl:
realce inicial (até 2 min) lento, médio ou rápido, e curva tipo I (persistente), II (platô) ou III (washout).
"Copiar para o laudo" copia a frase. Confira se a lesão não se moveu entre as fases.

**Subtração:** em qualquer fase do dinâmico, `Ctrl+Shift+S` cria "SUB fase 2 − fase 1", "SUB fase 3 − fase 1"...
no navegador de séries. Movimento entre as fases aparece como borda clara/escura nas interfaces.

**Subtração manual (`Ctrl+Alt+S`, *Reconstrução › Subtração manual com correção de movimento*):**

1. Escolha a **série com contraste** e o **pré-contraste** e clique em **Calcular subtração**. O programa já sugere a fase
   do quadro ativo menos a primeira fase. Valem quaisquer duas séries do exame no mesmo plano; os cortes são pareados
   pela posição, e matrizes diferentes são reamostradas.
2. Se a paciente se mexeu, vá ao corte e **arraste a imagem com o botão esquerdo**: o pré-contraste se desloca e a subtração
   é refeita na hora. **Ctrl + arrastar** gira. Os campos aceitam o ajuste fino em mm e graus (setas: 0,2), nos sentidos da tela.
   Se o movimento foi **entre cortes** (a anatomia do pré aparece em outro corte), use o campo **Entre cortes** ou **Alt +
   arrastar** para cima ou para baixo (60 pixels = um corte). O pré-contraste é buscado em outra profundidade e interpolado
   entre os dois cortes vizinhos; a janela mostra qual corte está em uso ("corte 12,5 do pré-contraste").
3. **Aplicar** escolhe o alcance: só neste corte, neste e nos seguintes ou em todos. Com vários cortes, o ajuste é somado ao
   que cada um já tem; assim dá para corrigir todos primeiro e refinar um a um depois.

- **Realçar o desalinhamento** põe a janela centrada em zero: as bordas pretas e brancas somem quando as fases coincidem.
- **Resíduo negativo:** média do sinal "a menos" no corte. O contraste só soma sinal, então quanto menor, melhor o
  alinhamento (o ruído impede chegar a zero). Use para comparar ajustes do mesmo corte.
- **Shift + arrastar**, os outros botões e a roda seguem normais. Desmarque "Ajustar arrastando na imagem" para medir.
- Medidas feitas na subtração são recalculadas com o ajuste. A descrição da série mostra "(movimento corrigido)".
- Para retomar, abra a ferramenta com a subtração no quadro. Os ajustes valem até fechar o programa.
- Movimento entre cortes costuma valer para o exame todo: aplique em todos os cortes e depois refine. Nos primeiros ou
  últimos cortes pode faltar pré-contraste naquela profundidade; aí a subtração do corte fica vazia, com aviso na janela.
- A interpolação entre cortes suaviza um pouco o pré-contraste (e reduz o ruído, o que por si só baixa o resíduo): na
  dúvida entre dois ajustes parecidos, confie na imagem.
- A correção é rígida: não corrige deformação da mama nem inclinação do corpo entre as fases. MIP e MPR feitos
  a partir da subtração devem ser refeitos depois do ajuste.

**Mapas coloridos:** `Ctrl+Shift+D` calcula, pixel a pixel e com a mesma regra da curva, quatro séries sobre a
anatomia da fase inicial:

- *Pico de realce* e *wash-in* (realce inicial, até 2 min): de vermelho escuro (pouco) a amarelo e branco (200% ou
  mais). Abaixo do início da janela aparece só a anatomia; a janela (W/L) muda a escala, como de costume.
- *Washout* (variação da última fase em relação à inicial): vermelho = queda (washout), amarelo = platô,
  azul = subida. Janela de −30% a +30%.
- *Tipo de curva*: I azul, II amarelo, III vermelho; a sonda mostra o tipo.

O fundo e os pixels com pico abaixo de 10% ficam sem cor; washout e tipo só aparecem onde o realce inicial é ≥ 50%,
para não colorir ruído. A elipse nos mapas mede só os pixels com valor. Repetir o comando substitui os mapas
anteriores. Os mapas orientam; a classificação da lesão continua sendo a da curva da ROI e da morfologia.

## MPR curvo

Para "esticar" um trajeto curvo (aorta, ilíacas, ureter, colédoco, coluna) numa imagem só:

1. Numa imagem axial, coronal, sagital ou de reconstrução, desenhe o trajeto com o **Polígono aberto** (`U`):
   clique ponto a ponto ao longo do centro da estrutura e termine com duplo clique (ou clique com outro botão).
2. `Ctrl+Shift+U` (*Reconstrução › MPR curvo pelo trajeto*). A reconstrução abre no quadro ao lado: o trajeto fica
   reto, de cima para baixo, com 4 cm de cada lado.
3. **Role as imagens** para girar o corte em torno do trajeto, 10° por imagem (0° é o plano em que o trajeto foi
   desenhado; 90°, o perpendicular). O canto inferior direito mostra o ângulo.

Distâncias ao longo e através do trajeto são reais, então dá para medir o comprimento de uma estenose ou de um
segmento. A série entra na lista de séries do exame como "MPR curvo".

## Volume 3D

`Ctrl+R` (ou o botão **3D**) abre a renderização de volume da série ativa numa janela separada.

| Mouse / tecla | Ação |
|---|---|
| arrastar | girar |
| `R` (botão **Girar**) | rotação contínua em torno do eixo vertical; clique de novo para parar |
| `Shift` ou `Ctrl` + arrastar | deslocar o limiar (para cima/direita mostra mais tecido; para baixo/esquerda, menos) |
| botão direito arrastando ou roda | zoom |
| botão do meio | mover |
| `1` a `6` | vistas anterior, posterior, direita, esquerda, superior e inferior |
| `W` (botão **Janela**) | arrastar com o botão esquerdo faz janelamento: vertical = nível, horizontal = largura |

**Janelamento no 3D:** além do arrasto, os controles **Nível** e **Largura** abaixo da imagem deslocam e
alargam/estreitam a curva do preset (largura em %, 100 % = preset original). **Janela padrão** volta ao preset.

Presets: **Ossos**, **Vasos (angio TC)**, **Pele**, **Tecidos moles** (em HU, para TC), **Realce (RM, PET)** e
**MIP** (relativos à faixa de valores do exame). "Salvar imagem..." grava um PNG; **Vídeo...** grava uma volta
completa (MP4, GIF ou AVI; número de quadros por volta e velocidade à escolha). Volumes grandes são reamostrados
(no máximo 384 voxels por eixo; o tamanho do voxel aparece no rodapé); durante o arrasto a imagem é calculada em
resolução menor e refeita ao soltar.

**Recorte:**

- **Remover mesa** (TC): apaga a mesa e o que estiver fora do corpo (em cada corte fica o maior bloco de tecido).
- **Corte frontal**: remove a parte mais próxima de quem olha, num plano paralelo à tela; o controle desliza o
  plano da frente para o fundo. Como acompanha a rotação, serve para "abrir" o tórax ou o crânio de qualquer lado.
- **Caixa de recorte**: limites direita–esquerda, anterior–posterior e pés–cabeça. "Restaurar recorte" volta tudo.

**Placa de vídeo:** com OpenGL 3.3 disponível, o 3D é calculado na GPU (imagem cheia mesmo girando); sem ele, usa
todos os núcleos do processador. O rodapé mostra "GPU: <placa>" ou "CPU: n núcleos". Para forçar a CPU, desmarque
*Configurações › Usar a placa de vídeo (GPU) no Volume 3D*.

## Volumetria de órgãos (fígado, baço, rins)

`Ctrl+Shift+V` (ou o ícone do fígado) abre a janela **Volumetria de órgãos**. Use TC com contraste, de preferência
na fase portal.

1. **Marcar ponto no fígado** e clique no parênquima (longe de vasos grandes e lesões). Pode ser num corte original
   ou numa reconstrução. O volume é montado e segmentado automaticamente; a máscara aparece em verde.
2. Se vazar para órgãos vizinhos, aumente a **Separação de órgãos** (mm) ou ajuste a **Densidade** e clique em
   **Calcular**. **Topo/Base = imagem atual** limitam os cortes (por exemplo, para excluir o coração).
   **Desfazer cálculo** volta à segmentação anterior ao último **Calcular**, com as correções do pincel e os
   parâmetros que ela tinha (até 10 cálculos para trás). Útil quando o recálculo ficou pior que o anterior.
3. **Pincel: incluir / apagar** corrige nos cortes originais (arrastar com o botão esquerdo; o botão direito e a
   roda continuam funcionando). `Ctrl+Z` desfaz. **Cortes acima / abaixo** (mm): o mesmo traço inclui ou apaga
   também nos cortes até essa distância para a cabeça e para os pés (0 = só o corte atual). No ajuste por
   cortes-chave o pincel age só na chave.
4. **Ressecção:** desenhe com a ferramenta Distância (`D`) a linha de ressecção num corte axial e clique em **Plano
   pela última linha**. O plano passa pela linha, perpendicular ao corte; os lados aparecem em laranja e azul.
   Escolha o lado **remanescente**.
5. Peso e altura vêm do DICOM quando existem; senão, preencha-os para obter a superfície corporal (Mosteller), o
   volume hepático padrão (Vauthey: −794,41 + 1267,28 × SC) e o remanescente em % do padrão.

6. **Ajuste por cortes-chave:** marque *Ajustar só nos cortes-chave a cada 10 mm* (o espaçamento pode mudar).
   Corrija com o pincel só nesses cortes, navegando com **◀ Anterior / Próximo ▶** (`Page Up` / `Page Down`);
   os cortes intermediários são refeitos por interpolação da forma e aparecem com a cor mais apagada. O resultado
   mostra também o volume por **Cavalieri** (soma das áreas dos cortes-chave × espaçamento).

**Copiar resultados** copia o texto para o laudo. Confira a máscara em todos os cortes antes de usar os valores.

### Baço e rins

Na mesma janela, o campo **Órgão** troca entre **Fígado, Baço, Rim direito e Rim esquerdo**. Cada órgão guarda a
própria segmentação, ponto, faixa de densidade, correções e desfazer. Os já calculados continuam desenhados mais
apagados (fígado verde, baço roxo, rim direito amarelo, rim esquerdo azul-claro). O fluxo é o mesmo: **Marcar
ponto**, ajustar e corrigir com o pincel.

- **Baço:** volume, eixos principais (comprimento × largura × espessura, pela análise de componentes principais da
  máscara), **índice esplênico** (C × L × E, referência 120 a 480 cm³) e volume estimado pelo índice (Prassopoulos:
  30 + 0,58 × índice). Aponta esplenomegalia se o volume passa de 314,5 mL, o índice de 480 cm³ ou o comprimento de
  13 cm.
- **Rins:** volume, eixos e densidade média de cada rim. Por padrão o seio renal fica de fora (volume do
  parênquima); marque *Incluir o seio renal* para o rim inteiro. Com os dois rins calculados, sai o **volume renal
  relativo** (% direito e esquerdo).

Os resultados e o texto copiado reúnem todos os órgãos calculados.

## Medição automática de lesões

`Shift+L` (ou o ícone **Lesão** na barra, ou *Reconstrução › Medir lesão*) e um clique no **centro da lesão**, num
corte original ou numa reconstrução. O programa segmenta a lesão em 3D (limiar na metade do contraste entre a lesão
e o tecido em volta, dentro de uma esfera de 80 mm) e cria uma medida bidimensional no corte axial de maior
diâmetro, com o contorno em laranja:

- **eixo longo × eixo curto perpendicular** (critério RECIST/OMS);
- **volume** (mL), **eixos 3D** (três diâmetros ortogonais principais) e extensão **craniocaudal**;
- densidade média (HU na TC).

O quadro vai para o corte medido, e a medida entra no painel de medidas (copiar para o laudo). Botão direito
cancela. Funciona melhor em lesões de borda nítida (nódulos, cistos, metástases, linfonodos). Se aparecer "a região
atingiu o limite", a lesão é mal definida ou encosta numa estrutura de mesma densidade: confira o contorno e, se
preciso, meça à mão.

**Ajustar a medida:** arraste as pontas dos eixos na imagem (o eixo curto continua perpendicular; o texto ganha
"Eixos ajustados à mão"). Para refazer a segmentação, *Reconstrução › Ajustar medida da lesão* (`Ctrl+Shift+L`):

- **Borda** (% do contraste): maior inclui mais da transição (lesão maior); menor fica mais justa;
- **Diâmetro máximo** da esfera de busca;
- **Sinal de referência**: a média do sinal da lesão usada para separá-la do tecido em volta. Automático = mediana
  em ~3 mm do ponto clicado (mostrada abaixo do campo). Desmarque *Automático* e suba ou desça em pequenos passos
  para o ajuste fino (lesão heterogênea, necrose, calcificação, realce periférico); o texto da medida mostra
  "Referência ajustada".

**Remedir** troca a medida anterior pela nova.

## Contador de vértebras

`Shift+V` (ícone de vértebras), em TC ou RM. Clique no centro do corpo vertebral: no 1º clique de cada exame o
programa pergunta qual é a vértebra e para que lado contar (descendo para os pés ou subindo para a cabeça); cada
clique seguinte marca a vértebra seguinte (C1 a C7, T1 a T12, L1 a L5, S1). Os rótulos ficam no espaço do paciente:

- nos planos **sagital e coronal** aparecem quando estão até 15 mm do corte (mais fortes no próprio corte);
- no **axial**, o rótulo aparece no corte que o contém e o alto do quadro mostra **Nível: L3** (vértebra marcada de
  altura mais próxima, até 20 mm).

Clicar de novo com o mesmo nome substitui; `Ctrl` + clique apaga o rótulo mais próximo. Em *Ferramentas › Contador
de vértebras*: opções (1ª vértebra e sentido), apagar o último, apagar os do exame e **copiar a contagem** para o
laudo. Confira a contagem: variações (vértebra de transição, 13 costelas) não são detectadas.

## Medidas guiadas

*Ferramentas › Medidas guiadas*. Uma janela pequena mostra o passo pedido; faça cada passo com o **botão esquerdo**
no corte que quiser (mude de corte, de série ou de plano entre os passos). Linhas: arrastar; pontos: clicar. O botão
direito, o do meio e a roda seguem normais, e **Shift** + botão esquerdo usa a ferramenta normal. As marcas ficam
desenhadas (fortes no corte em que foram feitas, tracejadas nos outros). **Desfazer** volta um passo, **Pular passo**
pula os opcionais, **Copiar frase** copia o resultado e **Inserir no laudo** o envia ao texto do laudo. O lado
(automático, direita ou esquerda) entra na frase.

| Tecla | Medida | Passos |
|---|---|---|
| `Ctrl+Alt+T` | **Distância TA-GT** (joelho) | linha tangente aos côndilos posteriores; ponto mais profundo da garganta troclear; ponto mais anterior da tuberosidade anterior da tíbia. A distância é medida ao longo da linha condilar (normal até 15 mm; 15 a 20 mm limítrofe; acima de 20 mm aumentada, na TC) |
| `Ctrl+Alt+N` | **Estenose carotídea** (NASCET / ECST) | menor diâmetro da luz residual; diâmetro da carótida interna distal normal (NASCET); diâmetro estimado do bulbo no ponto da estenose (ECST, opcional). NASCET = (1 − luz ÷ ACI distal) × 100; ECST = (1 − luz ÷ bulbo) × 100 |
| `Ctrl+Alt+J` | **Cálculo renal** | maior diâmetro do cálculo (a densidade média e máxima em UH é medida no círculo desse diâmetro); polos superior e inferior do rim (opcionais). O grupamento calicinal é sugerido pelo terço da altura entre os polos; o lado, pela posição no corte, se não for escolhido. Ex.: "Cálculo no grupamento calicinal inferior do rim esquerdo, medindo 6,2 mm, com densidade média de 950 UH (máxima de 1.210 UH)." |
| `Ctrl+Alt+P` | **Derrame pleural** (Hazlinger) | espessura máxima da lâmina líquida no plano axial (b, em cm). Volume = 0,365 × b³ − 4,529 × b² + 159,723 × b − 88,377 (mL), arredondado a 10 mL. Referência: Hazlinger M et al., Biomed Pap Med Fac Univ Palacky Olomouc Czech Repub. 2014;158(1):107-11 |
| `Ctrl+Alt+C` | **Contador de arcos costais** | cada clique marca o arco seguinte (D1, D2... ou E1, E2...), com o primeiro número e o sentido escolhidos na janela; no lado automático, o lado vem da posição no corte. A frase resume os arcos marcados de cada lado |
| `Ctrl+Alt+V` | **Colapso vertebral** (% de redução da altura) | no sagital: menor altura do corpo colapsado; altura da vértebra normal acima; da normal abaixo; altura posterior do próprio corpo. Basta uma referência; as outras podem ser puladas. Redução = (1 − menor altura ÷ referência) × 100, em que a referência é a média das vizinhas (ou a única marcada) e, sem vizinha normal, a altura posterior. Classifica por Genant: abaixo de 20% sem redução significativa; 20–25% grau 1; 26–40% grau 2; acima de 40% grau 3 (J Bone Miner Res. 1993;8(9):1137-48) |

No colapso vertebral, a vértebra citada na frase vem do contador de vértebras (rótulo a até 20 mm da medida) ou da lista
*Vértebra*. Meça as referências na mesma porção do corpo (anterior, média ou posterior) e pule a vizinha que também esteja
deformada. O percentual aparece ao lado da linha na imagem. Ex.: "Redução moderada da altura do corpo vertebral de L1, de
cerca de 36% (menor altura de 16,0 mm; referência de 25,0 mm, média das vértebras adjacentes), grau 2 de Genant."

A sugestão do grupamento calicinal é aproximada (o rim pode estar rodado ou ter duplicidade); confira na imagem.

## Painel de medidas e volume

O painel **Medidas** (à direita) lista todas as medidas da sessão, com série e número da imagem.

- **Duplo clique:** vai para a imagem da medida.
- **Volume (elipsoide):** usa os 3 diâmetros mais recentes (distâncias ou eixos de bidimensional), ou os
  selecionados. Fórmula: a × b × c × 0,523. Exemplo de nódulo de tireoide: bidimensional no corte transversal e
  distância no longitudinal.
- **Copiar para o laudo:** copia as medidas (todas ou as selecionadas) e o volume como texto.

### Mesmo nome entre exames (controle)

As medidas com diâmetro (distância, bidimensional, lesão) ficam gravadas por exame, com a posição no paciente. Ao
medir no **controle**, o programa procura no **exame anterior do mesmo paciente** a medida que está no mesmo lugar
(até 30 mm, depois do deslocamento do alinhamento pela anatomia quando a comparação `K` foi usada):

- a medida atual recebe o **mesmo nome** (ex.: *Lesão 1*); se a do anterior ainda não tinha nome, as duas ganham o
  próximo *Lesão N*;
- a coluna **Anterior** mostra o valor e a data do anterior e a variação do maior diâmetro
  (ex.: *anterior 10,0 mm em 01/06/2026; +50,0%*); o nome aparece também no rótulo da medida na imagem;
- **botão direito › Nomear medida...** escolhe outro nome: primeiro os do anterior mais perto, depois o próximo
  *Lesão N*, ou digite um nome livre. Dar o nome de uma medida do anterior liga as duas. *Tirar o nome* desfaz;
- **Copiar para o laudo** leva o nome e o valor anterior: *Lesão 1 — S2 Im 12 — Distância: 15,0 mm (anterior
  10,0 mm em 01/06/2026; +50,0%)*.

As medidas são gravadas a cada alteração e ao fechar o exame. Abrir de novo um exame sem medir não apaga o que já
estava gravado.

**Imagens-chave** (embaixo, na mesma coluna): `Ctrl+K` (ou *Arquivo › Marcar imagem-chave*, ícone de estrela) guarda
a imagem do quadro ativo como está na tela (janela, zoom, medidas). Elas se acumulam com miniatura e legenda
(série e imagem):

- **duplo clique** volta à imagem;
- **Copiar** (ou `Ctrl+C` na lista): uma selecionada vai como está; várias (ou nenhuma selecionada = todas) viram uma
  grade com legenda numerada, pronta para colar no laudo, no Word ou no e-mail;
- **arrastar** as miniaturas para outro programa leva a imagem;
- **Salvar...** grava PNG/JPEG; **Apagar** (ou `Del`) tira da lista.

## Janela e arquivos

| Tecla | Ação |
|---|---|
| `Ctrl+O` | abrir pasta / CD |
| `Alt+Home` | tela inicial (atalhos para abrir e exames recentes); de novo volta ao exame |
| `Ctrl+W` | fechar o exame do quadro ativo sem fechar o programa (a distribuição dos quadros fica gravada) |
| `Ctrl+Alt+W` | fechar todos os exames |
| `Ctrl+Alt+L` | salvar a tela (layout, séries, reconstruções e janelas) como protocolo de visualização |
| `Ctrl+Shift+O` | abrir arquivos (inclusive exame compactado em .zip) |
| `Ctrl+B` | banco de exames (exames deste computador) |
| `Ctrl+I` | importar pasta ou CD para o banco |
| `Ctrl+Shift+F` | consultar PACS |
| `Ctrl+Shift+U` | MPR curvo pelo último polígono aberto do quadro ativo |
| `Ctrl+Shift+E` | laudo: modelos, macros, medidas, imagens-chave, PDF e Word |
| `Ctrl+Shift+K` | calculadoras (Fleischner, Lung-RADS, TI-RADS, BI-RADS, LI-RADS, PI-RADS, Bosniak, O-RADS) |
| `Ctrl+C` | copiar a imagem do quadro ativo (com medidas) para colar em outros programas; a medida selecionada também é copiada, para `Ctrl+V` em outra imagem |
| `Ctrl+V` | colar a medida copiada na imagem do quadro ativo |
| `Ctrl+E` | exportar PNG/JPEG |
| `Ctrl+Alt+E` | exportar vídeo (cine) do quadro ativo: MP4, GIF ou AVI |
| `Ctrl+L` | ligar/desligar sincronização de rolagem (cada quadro pré-carrega a própria série; um quadro que ainda não tem a imagem na memória mostra a anterior por um instante, sem travar a rolagem) |
| `Ctrl+Alt+D` | **sincronizar a partir dos cortes atuais**: mantém ao rolar a diferença entre os quadros (veja abaixo) |
| `Alt` + roda | rolar **só o quadro sob o mouse**; com a sincronização ligada, a diferença nova passa a valer |
| `Ctrl+Shift+W` | sincronizar janela/nível entre séries da mesma modalidade |
| `Ctrl+Shift+Z` | sincronizar zoom e posição (só entre séries do mesmo plano: axial com axial, coronal com coronal, sagital com sagital) |
| `O` | mostrar/ocultar textos sobre a imagem |
| `Ctrl+Shift+H` | ocultar/mostrar os dados do paciente (nome, ID, nascimento, instituição) |
| `Ctrl+,` | configurações (presets de janela, cache, lupa, comportamento) |
| `T` | tags DICOM |
| `F` | maximizar viewport |
| `Shift+L` | medir lesão automaticamente (clique no centro da lesão) |
| `Ctrl+Shift+L` | ajustar a medida da última lesão (borda, diâmetro máximo, sinal de referência) |
| `Ctrl+K` | marcar imagem-chave |
| `F11` | tela cheia |

**Sincronizar a rolagem depois de um ajuste manual:** no mesmo exame, a sincronização normal leva os quadros à mesma
posição real no paciente. Se houve movimento entre as séries, ou para comparar exames, dá para fixar outra correspondência:

- **Alt + roda** sobre um quadro acerta só ele. Depois, role normalmente: os outros seguem com a diferença mantida.
- Ou desligue a sincronização (`Ctrl+L`), role cada quadro até a mesma anatomia e use **Visualizar › Sincronizar a partir
  dos cortes atuais** (`Ctrl+Alt+D`), que fixa a diferença e religa.
- Os quadros mostram **"Rolagem ajustada à mão"**, com a diferença em mm quando são do mesmo exame. As linhas de referência
  continuam na posição real.
- O ajuste é guardado para cada par de séries, também ao trocar o layout, até fechar o programa. *Visualizar › Zerar ajuste
  manual da rolagem* volta à posição real. Vale para séries diferentes no mesmo plano (axial com axial etc.).

Ao abrir um exame (pasta, CD, .zip ou arrastar), as imagens aparecem enquanto o exame ainda está sendo lido: as
séries entram na lista conforme são encontradas e a barra de status mostra o progresso (com **Cancelar**). Cada
miniatura mostra no canto o número de imagens da série.

**Lista de estudos e séries:** cada passo da roda do mouse anda cerca de meia série, com movimento suave. As séries que
estão nos quadros têm contorno na miniatura: **laranja** a do quadro ativo e **azul** as dos outros. A lista fica no
mesmo ponto quando chegam séries novas ou se cria uma reconstrução.

**Pesquisar séries (`Ctrl+F`):** a barra no topo da lista filtra enquanto você digita, em todos os exames abertos.

- Procura na descrição da série, no plano (axial, coronal ou sagital, mesmo que a descrição não diga), na modalidade, no
  número da série, na descrição e data do exame e no nome do paciente. Não diferencia acentos nem maiúsculas.
- Várias palavras valem em qualquer ordem: `t2 sag`, `dif 1000`, `2025 flair`.
- `↑` `↓` escolhem entre as encontradas, `Enter` abre no quadro ativo e `Esc` limpa. Arrastar e duplo clique seguem iguais.
- Abaixo da barra aparece quantas foram encontradas ("3 de 40 séries"). Ao limpar, a lista volta na série do quadro ativo.

## Banco de exames

| Ação | Resultado |
|---|---|
| Digitar nome, ID ou descrição | filtra na hora (sem diferenciar acentos e maiúsculas: "jose" encontra "JOSÉ") |
| Período / modalidade | filtros rápidos (hoje, ontem, 7 dias, 30 dias, 12 meses ou período) |
| Duplo clique no exame | abre no visualizador |
| Importar CD/DVD | procura o disco com DICOMDIR e copia tudo para a biblioteca |
| Gravar CD/pendrive | DICOMDIR + visualizador; para CD, grave a pasta pelo Explorer ("Enviar para › Unidade de DVD") |
| Enviar ao PACS | envia os exames selecionados (C-STORE) |
| Exportar anonimizado | cópia sem nome, ID, nascimento, instituição e médicos, com novos UIDs |
| Aba PACS → Consultar | busca no PACS com os mesmos filtros (sem filtro, só os exames de hoje) |
| Duplo clique no resultado do PACS | baixa e abre |

No cadastro do PACS (*Configurações › Banco e rede*), a coluna **Formato** escolhe como as imagens são pedidas no
C-GET (Automático, Explicit VR Little Endian, Implicit VR Little Endian ou JPEG sem perda). Se muitas imagens
falharem no download, troque para *Explicit VR Little Endian*.

Ao abrir um exame, o anterior do mesmo paciente é baixado do PACS em segundo plano (se ligado nas configurações):
a barra de status avisa, e `K` compara.

Se o programa fechar ao abrir: veja `erro.txt` em `%LOCALAPPDATA%\LaudoViewer\LaudoViewer` (envie ao suporte).
`LaudoViewer.exe --redefinir-janela` abre sem a posição gravada da janela e das barras.

Linha de comando: `LaudoViewer.exe --importar E:\` importa o CD da unidade E:, e `--biblioteca D:\Exames` usa
outra pasta de biblioteca nesta execução. Veja também [rede-pacs.md](rede-pacs.md).

## Ajuda

*Ajuda › Sobre o Natila Dicom Viewer* mostra a versão, a data da compilação, os créditos de desenvolvimento e a validade da
licença.

## Atualização automática

O Natila Dicom Viewer procura versões novas na página de versões do projeto no GitHub **uma vez por dia**, alguns segundos
depois de abrir (sem internet, nada acontece). Quando há versão nova:

1. baixa o instalador em segundo plano (a barra de status mostra o andamento);
2. confere o arquivo pela soma de verificação SHA-256 publicada junto (arquivo que não confere é descartado) e só
   aceita endereços HTTPS do GitHub;
3. avisa que a versão está pronta, com as novidades em *Mostrar detalhes*: **Instalar agora** fecha o programa
   (gravando exames abertos, medidas e layout), instala e abre de novo; **Instalar ao fechar** instala quando você
   fechar o programa.

A instalação é silenciosa, por cima da atual e na mesma pasta: licença, configurações, atalhos, barra, protocolos e
banco de exames continuam. Instalação por usuário não pede administrador; instalação para todos os usuários (em
Arquivos de Programas) pede a confirmação do Windows. Como o instalador não tem assinatura digital paga, o Windows
pode mostrar o aviso de editor desconhecido.

*Ajuda › Procurar atualizações...* procura na hora. Para desligar: *Configurações › Visualização › Atualizar
automaticamente pela internet*.

## Licença e aviso de uso

O programa abre só com uma chave de licença válida (começa por `LV1-`), emitida pelo autor e com data de vencimento.
Na primeira abertura, ou se a licença vencer, aparece a janela de ativação com o **aviso de uso não médico**:

- marque *Li e concordo com o aviso de uso não médico*;
- cole a chave e clique em **Ativar**.

A mesma janela mostra o **identificador do computador**, para licenças presas a um computador. Para ver a validade
ou trocar a chave: *Ajuda › Licença e aviso de uso*. Faltando 15 dias ou menos, o programa avisa ao abrir.

Detalhes, instalador e Gerenciador de licenças: [licencas.md](licencas.md).

## Calculadoras

`Ctrl+Shift+K` (*Ferramentas › Calculadoras*) abre uma janela com uma aba por sistema:

| Aba | Versão | Entradas |
|---|---|---|
| Fleischner | 2017 | tipo, tamanho (média dos eixos), componente sólido, único/múltiplos, risco |
| Lung-RADS | v2022 | tipo, diâmetro médio, componente sólido, evolução (basal, novo, crescendo, estável), 4X, S |
| TI-RADS | ACR 2017 | composição, ecogenicidade, forma, margem, focos ecogênicos, maior dimensão |
| BI-RADS | 5ª edição | exame, categoria, composição mamária |
| LI-RADS | TC/RM v2018 | tamanho, achados maiores, auxiliares, LR-M, tumor em veia |
| PI-RADS | v2.1 | zona, escores de T2 e difusão, contraste dinâmico |
| Bosniak | 2019 | parede, septos, irregularidade, nódulo, ou massa homogênea (tipos da classe II) |
| O-RADS US | v2022 | tipo de lesão, tamanho, escore de cor, projeções papilares, menopausa, ascite |

O resultado mostra a categoria, o risco e a conduta sugerida, além de uma frase pronta (editável) para o laudo:
**Copiar para o laudo** leva a frase para a área de transferência. **Usar última medida** preenche o tamanho com a
medida mais recente: a média dos eixos da bidimensional para nódulo pulmonar, o maior eixo nos demais. As
calculadoras apoiam a classificação; confira sempre os critérios na publicação original.

## Laudo

`Ctrl+Shift+E` (*Ferramentas › Laudo*) abre o editor de laudo do exame do quadro ativo.

- **Modelo:** vem escolhido pela modalidade e pela descrição do exame (TC de crânio, tórax e abdome; RM de crânio; US
  de abdome e de tireoide; mamografia; RX de tórax). **Aplicar modelo** preenche o texto com os campos do exame, e o
  cursor fica no começo da análise.
- **Campos dos modelos:** `{paciente}`, `{id}`, `{idade}`, `{sexo}`, `{nascimento}`, `{data_exame}`, `{exame}`,
  `{modalidade}`, `{instituicao}`, `{hoje}`, `{medidas}` e `{medico}`. Uma linha só com `{medidas}` some quando não
  há medidas.
- **Modelos...:** crie, duplique, edite ou apague modelos. Linhas em MAIÚSCULAS terminadas em ":" viram títulos.
- **Macros:** digite `@chave` e espaço para inserir uma frase, por exemplo `@normal`, `@esteatose`, `@ateroma` ou
  `@correl`. **Macros...** edita a lista.
- **Inserir medidas** e **Inserir imagens-chave** levam para o texto o que está no painel de medidas e as imagens
  marcadas com `Ctrl+K`. Nas calculadoras, **Inserir no laudo** leva a frase da classificação.
- `Ctrl+B`, `Ctrl+I` e `Ctrl+U` (dentro do laudo): negrito, itálico e sublinhado.
- **Exportar PDF** e **Exportar Word (.docx)** gravam o laudo com cabeçalho (clínica, paciente, data do exame) e
  rodapé. **Cabeçalho e assinatura...** define o nome da clínica, uma linha extra e o médico.
- O rascunho de cada exame é guardado sozinho e volta quando o laudo do mesmo exame é reaberto.

## Orientação automática dos cortes

Séries gravadas fora da orientação padrão (por exemplo, algumas RM de mamas) são giradas e/ou espelhadas na tela ao
abrir: no **axial**, anterior para cima e direita do paciente à esquerda do quadro; no **coronal**, cabeça para cima e
direita do paciente à esquerda; no **sagital**, cabeça para cima e anterior à esquerda. O canto inferior direito mostra
"Orientação automática" e as letras de orientação nas bordas acompanham. Os arquivos não são alterados. Para desligar:
*Configurações › Orientar os cortes automaticamente*.

## Exportar anonimizado

*Arquivo › Exportar exame anonimizado...* grava uma cópia do exame do quadro ativo (ou só da série ativa) numa pasta,
com outro nome e ID, sem nascimento, instituição e médicos, com UIDs novos e, se quiser, sem as datas e sem os campos
privados do fabricante. Os arquivos originais não mudam. Texto gravado na própria imagem (ultrassom, capturas de tela)
não é removido: confira antes de compartilhar.

## Limpeza automática da biblioteca

*Configurações › Banco e rede › Apagar exames da biblioteca com mais de N dias*: ao abrir o programa, os exames
importados ou recebidos há mais tempo que isso são apagados da biblioteca (com as cópias dos arquivos), em segundo
plano. Exames abertos na tela ficam, e pastas ou CDs abertos direto nunca são tocados. "nunca" (0) desliga.

## Recuperação após travamento

Enquanto o programa está aberto, ficam gravados os exames da tela, a distribuição dos quadros e as medidas. Se o
Natila Dicom Viewer fechar de forma inesperada (queda de energia, travamento), na próxima abertura ele pergunta se quer
reabrir tudo como estava. O rascunho do laudo já é guardado sozinho e volta ao abrir o laudo do exame.

## Estatísticas das ROIs

`Ctrl+Shift+R` (*Ferramentas › Estatísticas das ROIs*) lista todas as ROIs (elipse, retângulo e polígono) com área,
média, desvio-padrão, mediana, mínimo, máximo e número de pixels, e mostra o histograma da ROI selecionada.

- **Copiar ROI para as outras séries:** põe a ROI selecionada no mesmo lugar (mesma posição no paciente) nas outras
  séries do exame com o mesmo plano, no corte mais próximo: fases do contraste, sequências da RM.
- **Washout adrenal:** selecione 3 ROIs (sem contraste, portal e tardia de 15 min, na ordem das séries) ou 2 (portal e
  tardia). A calculadora mostra o washout absoluto e o relativo e se é compatível com adenoma (absoluto ≥ 60% ou
  relativo ≥ 40%; sem contraste ≤ 10 UH = adenoma rico em lipídio). Também dá para digitar em *Calculadoras › Washout
  adrenal*.
- **Copiar tabela**, **Exportar CSV** (abre no Excel) e **Inserir no laudo**.

## Acompanhamento de lesões (RECIST)

`Ctrl+Alt+R` (*Ferramentas › Acompanhamento de lesões*) abre a tabela do paciente: lesões-alvo nas linhas e exames
nas colunas, com soma dos diâmetros, variação em relação ao basal e ao nadir e a resposta. Critério: **RECIST 1.1** ou
**mRECIST** (carcinoma hepatocelular: diâmetro do tumor viável com realce arterial).

1. No exame basal, meça a lesão (distância `D`, bidimensional ou medição automática `Shift+L`) e clique em
   **Nova lesão-alvo** (local: órgão, segmento). Com "linfonodo" no local, ele é marcado como linfonodo e vale o eixo
   curto.
2. No exame de controle, meça de novo, selecione a lesão e clique em **Usar última medida**, ou digite o valor na
   coluna do exame atual.
3. Informe as lesões não-alvo e se há lesão nova. A resposta aparece na hora: RC, RP (soma ≤ −30% do basal), DE ou
   DP (soma ≥ +20% do nadir e ≥ 5 mm, lesão nova ou progressão das não-alvo).
4. **Inserir no laudo** leva o resumo (diâmetros basal → atual, soma, variações e resposta).

O acompanhamento fica gravado por paciente (ID) e volta nos próximos exames. Avisos aparecem se houver mais de 5
lesões-alvo, mais de 2 por órgão ou lesões abaixo do tamanho mínimo no basal.

## Cine e vídeo

**Cine:** `Espaço` toca/pausa a série do quadro ativo; `+` / `−` mudam a velocidade (séries com tempo de quadro,
como US e angiografia, começam na velocidade gravada).

**Exportar vídeo** (`Ctrl+Alt+E`, *Arquivo › Exportar vídeo (cine)...*): grava as imagens do quadro ativo como estão
na tela (janela, zoom, medidas, anotações e textos). Escolha:

- **Formato:** **MP4 (H.264)**, que abre em qualquer celular, PowerPoint ou WhatsApp; **GIF animado**, que repete
  sozinho e cola em apresentações; **AVI (Motion JPEG)**, sem perda visível. No Windows o MP4 usa o codificador do
  próprio sistema (Media Foundation). Nas edições "N" sem o pacote de mídia, use GIF ou AVI.
- **Velocidade** (quadros/s), padrão igual à do cine;
- **Imagens:** de/até (trecho da série); **ida e volta** para um GIF que vai e volta sem salto.

No **Volume 3D**, o botão **Vídeo...** grava uma volta completa em torno do eixo vertical da tela, a partir da vista
atual.

Para enviar para fora do serviço, oculte antes os dados do paciente (`Ctrl+Shift+H`).
