# Changelog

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
