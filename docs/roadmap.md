# Roadmap

## Fase 1: visualizador 2D ✅ (v0.1)

- [x] Abrir pasta, CD/DVD, arquivos e arrastar e soltar
- [x] Abrir exames compactados em .zip (v0.13.1)
- [x] Barra com ícones, ferramenta Rolar imagens e atalhos personalizáveis (v0.14)
- [x] Layout em grade até 6 × 8, com preenchimento automático dos quadros (v0.15)
- [x] Ferramenta por botão do mouse, botão de reconstrução e várias janelas sincronizadas (duas telas) (v0.16)
- [x] JPEG, JPEG-LS, RLE, MONOCHROME1, cor, multiframe
- [x] Layouts, miniaturas, cine, sincronização, linhas de referência
- [x] Exportação de vídeo (MP4, GIF, AVI) do cine e da rotação 3D (v0.30)
- [x] Janela/nível, presets de TC, inverter, girar, espelhar
- [x] Distância, ângulo, Cobb, ROIs com HU, sonda, seta
- [x] Distância em 3D entre cortes: clique, rolagem, clique (v0.43)
- [x] `Ctrl+C` copia a imagem do quadro ou do 3D para colar em outros programas, em alta resolução (v0.44)
- [x] Calibração de RX/MG e de US
- [x] Tags DICOM, exportar, copiar para o laudo
- [x] Teste automatizado e build automático no Windows

## Fase 2: fluxo de laudo (em andamento)

- [x] Hanging protocol de mamografia: 4 incidências costas com costas, aplicado automaticamente
- [x] Mamografia atual × anterior (páginas CC e MLO)
- [x] Comparação com exame anterior para TC/RM/RX (série correspondente + sincronismo por deslocamento)
- [x] Comparação: anterior aberto da biblioteca, escolha do anterior e alinhamento pela anatomia (v0.27)
- [x] Protocolos de visualização configuráveis pelo usuário (layout e séries por tipo de exame, automáticos) (v0.19)
- [x] Sincronizar janela e zoom entre viewports (zoom só entre séries do mesmo plano, v0.39.2)
- [x] Linhas de referência só do quadro ativo (v0.39.3)
- [x] Copiar e colar medidas entre imagens e quadros; curva de realce com polígono e mão livre; Shift/Ctrl + arrastar configuráveis (v0.40)
- [x] Rótulo ATUAL / ANTERIOR 1, 2, 3... em cada quadro (v0.41)
- [x] Nome da série em destaque embaixo de cada quadro (v0.50)
- [x] TAGS DICOM à escolha nos cantos da imagem (v0.51)
- [x] Trocar quadros de lugar arrastando pelo canto superior esquerdo (v0.52)
- [x] Lista de séries com rolagem suave e destaque das que estão na tela; distribuição gravada com reconstruções e exame anterior (v0.42)
- [x] Barra de pesquisa na lista de estudos e séries (v0.46)
- [x] Lupa
- [x] Medida bidimensional (eixo maior × menor) e volume por elipsoide
- [x] Painel de medidas com cópia para o laudo
- [x] Anotação de texto, com ou sem seta (v0.23.1)
- [x] Tela de configurações: presets de janela, cache, lupa, comportamento
- [x] Configurações: atalhos editáveis (Arquivo › Atalhos de teclado) e layout padrão por tipo de exame (protocolos, v0.19)
- [ ] Salvar medidas (DICOM Presentation State) e exibir as que vêm do PACS

## Fase 3: dados e rede ✅ (v0.4 e v0.5)

- [x] Banco local (SQLite): histórico, busca por nome/ID/data/modalidade, sem diferenciar acentos
- [x] Importar CD/pasta para a biblioteca (cópia organizada por paciente/estudo/série) ou só referenciar
- [x] Anonimizar e exportar em DICOM
- [x] Gravar CD/pendrive com DICOMDIR e visualizador
- [x] Receber do PACS e das modalidades (C-STORE SCP) com C-ECHO
- [x] Consultar e baixar do PACS (C-FIND, C-MOVE ou C-GET)
- [x] Formato de transferência por PACS (automático, Explicit/Implicit VR Little Endian, JPEG sem perda) e nova
  tentativa sem compressão quando o PACS falha (v0.38)
- [x] Enviar para o PACS (C-STORE SCU)
- [x] Busca automática do exame anterior do paciente no PACS ao abrir um exame
- [x] Limpeza automática da biblioteca (apagar exames com mais de N dias) (v0.26)
- [x] JPEG 2000 (OpenJPEG): abre, recebe e guarda sem recomprimir (v0.10). HTJ2K quando o DCMTK conhecer a sintaxe

## Fase 4: avançado (em andamento)

- [x] MPR ortogonal com cruz (v0.6, sem VTK: reconstrução própria, com correção de gantry inclinado)
- [x] MIP / MinIP / média com espessura ajustável, também no plano de aquisição
- [x] MPR oblíquo: `Ctrl` + arrastar com a cruz gira os planos (v0.7)
- [x] MPR curvo pelo trajeto do polígono aberto, com rotação em torno do trajeto (v0.24)
- [x] Renderização de volume 3D com presets (ray casting próprio, v0.9)
- [x] 3D: caixa de recorte, corte frontal e remoção da mesa (v0.11)
- [x] 3D na placa de vídeo (OpenGL 3.3), com volta automática para a CPU (v0.17)
- [ ] 3D: escultura (apagar região desenhada)
- [x] Enhanced CT/MR (multiframe com functional groups): geometria, rescale e janela por quadro; fases, valores de b e ecos separados em séries (v0.8)
- [x] RM: mapa ADC (difusão com 2 ou mais valores de b) e curva de realce da ROI no dinâmico, com tipo I/II/III (v0.12)
- [x] RM: mapas paramétricos do dinâmico (pico, wash-in, washout e tipo de curva em cores) e subtração automática (v0.13)
- [x] RM: subtração manual com escolha das séries e correção de movimento no plano, corte a corte (v0.47), e entre cortes (v0.48)
- [x] Volumetria hepática: segmentação 3D por clique, pincel, plano de ressecção e fígado remanescente (v0.17)
- [x] Volumetria hepática por cortes-chave (10 mm) com interpolação e Cavalieri (v0.18)
- [x] Volumetria hepática: pincel com alcance em mm nos cortes vizinhos (v0.20) e desfazer cálculo (v0.20.1)
- [x] Medição automática de lesões: volume, eixos RECIST e diâmetros 3D com um clique (v0.18)
- [x] Acompanhamento de lesões por RECIST 1.1 / mRECIST, com resposta e texto para o laudo (v0.27)
- [x] Medidas com o mesmo nome entre exames: sugestão da lesão correspondente do anterior e variação (v0.29)
- [x] Estatísticas das ROIs: histograma, mediana, CSV, cópia para as outras séries e washout adrenal (v0.27)
- [x] Barra de reconstrução e atalhos de plano sem abrir o MPR; janelamento no 3D (v0.18)
- [x] Leitura progressiva do exame (imagens e séries aparecem durante a leitura) (v0.18)
- [x] Medida em polígono fechado e aberto; cursor por ferramenta; oblíquo no quadro com ajuste do plano (v0.19)
- [x] Barra de ferramentas personalizável, série em tela inteira, troca de série pelo botão direito, Girar no 3D (v0.19)
- [x] Contador de vértebras (TC/RM), imagens-chave, ajuste de medidas e do sinal de referência da lesão (v0.20)
- [x] MPR oblíquo em 3 planos pelas linhas de referência e oblíquo orbital no quadro (v0.20)
- [x] Pivotar (swivel) o plano do quadro em torno de um ponto clicado, no lugar do oblíquo orbital (v0.39)
- [x] Segmentação de outros órgãos: baço (índice esplênico) e rins (volume relativo) (v0.28)

## Distribuição

- [x] Instalador para Windows (Inno Setup) com aviso de uso não médico e chave de licença (v0.21)
- [x] Licenças assinadas com validade, opcionalmente presas ao computador, e Gerenciador de licenças (v0.21)
- [x] Instalador publicado na página Releases do GitHub a cada versão marcada (v0.21)
- [ ] Assinatura de código do instalador (evita o aviso do SmartScreen; exige certificado pago)
- [x] Atualização automática pela página de versões do GitHub: baixa, confere (SHA-256) e instala em silêncio (v0.37)

## Interface

- [x] Tela inicial com atalhos para abrir e exames recentes (v0.22)
- [x] Abrir CD/DVD procurando o DICOMDIR nas unidades (v0.22)
- [x] Rolagem rápida em MIP/MinIP/média (cache de cortes finos) (v0.22)
- [x] Textos dos cantos sem sobreposição em quadros estreitos (v0.22.2)
- [x] Orientação automática dos cortes: anterior para cima, direita do paciente à esquerda (v0.25.1)
- [x] Fechar o exame sem fechar o programa (v0.26)
- [x] Distribuição dos quadros gravada por exame e vários layouts salvos com nome (v0.26)
- [x] Exportar anonimizado direto do exame aberto (v0.26)
- [x] Recuperação após travamento: reabre exames, quadros e medidas (v0.26)
- [x] MPR em janela separada e atalho para ocultar as linhas do MPR (v0.31)
- [x] Reajuste de elipse/retângulo/distância por alças e círculo perfeito com Shift (v0.31)
- [x] Rolagem sincronizada sem travar: pré-carregamento por quadro e leitura em segundo plano (v0.31.1)
- [x] Rolagem sincronizada com ajuste manual da diferença entre cortes, também no mesmo exame (v0.49)
- [x] Tela salva como protocolo de visualização, com reconstruções e janelas, replicada em exames do mesmo tipo (v0.32)
- [x] Separar sequências agrupadas numa série (difusão, em fase/fora de fase, dinâmico...) com Ctrl+F5 (v0.33)
- [x] ROI à mão livre, quadro de texto das medidas arrastável e botão de nova janela (v0.34)
- [x] Medidas guiadas: TA-GT, NASCET/ECST, cálculo renal com grupamento calicinal, derrame pleural (Hazlinger) e contador de arcos costais (v0.34)
- [x] Medida guiada de colapso vertebral: % de redução da altura e grau de Genant (v0.45)
- [x] Alinhamento automático da TC de crânio (plano médio sagital e CA-CP) (v0.34), no próprio quadro (v0.42)
- [x] Barra de ferramentas em abas (Início, Medidas, Reconstrução, Análise), personalizáveis; F8/F9 ocultam a barra e as séries (v0.35)
- [x] Abas padrão Início / Medidas / Avançadas / Reconstrução, ícones para todos os comandos e Rolar no `R` (v0.36)

## Fase 5: laudo e inteligência

- [x] Modelos de laudo com campos automáticos e macros (v0.25)
- [x] Calculadoras: BI-RADS, TI-RADS, LI-RADS, PI-RADS, Lung-RADS, Fleischner, Bosniak, O-RADS (v0.23)
- [x] Enviar medidas, imagens-chave e calculadoras para o texto do laudo (v0.25)
- [x] Exportar laudo em PDF / DOCX (v0.25)
- [ ] Ditado por voz offline (whisper.cpp)
- [ ] IA local (ONNX Runtime): segmentação de órgãos, nódulos pulmonares
