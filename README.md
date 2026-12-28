# Natila Dicom Viewer

Visualizador DICOM **offline** para laudo radiológico, feito em C++17 com Qt 6 e DCMTK. É inspirado no fluxo de
trabalho do RadiAnt e cobre as modalidades do dia a dia: **TC, RM, RX, ultrassom e mamografia**.

> **Uso não médico.** O programa é para estudo, ensino e pesquisa. Não é dispositivo médico, não tem registro na
> ANVISA e não deve ser usado para diagnóstico ou laudo. Medidas e valores podem conter erros.

**Instalar:** baixe o instalador em *Releases* e cole a chave de licença recebida do autor. Veja
[docs/licencas.md](docs/licencas.md).

![Tela do Natila Dicom Viewer](docs/img/tela-principal.png)

## Recursos (v0.6)

- **Abertura:** pasta, CD/DVD, arquivos avulsos, exames compactados em .zip e arrastar e soltar do Explorer. Remove
  imagens duplicadas.
- **Formatos:** sem compressão, JPEG, JPEG-LS, RLE e JPEG 2000. Imagens 8/16 bits, MONOCHROME1, cor (US/Doppler), multiframe (cine) e Enhanced CT/MR (multiframe com geometria por quadro, com MPR).
- **Visualização:** layouts de 1×1 a 6×8 (escolhidos numa grade), miniaturas, cine, sincronização de rolagem, linhas de referência, inverter,
  girar e espelhar.
- **Janela/nível:** pelo mouse, janela do DICOM ou automática, 9 presets de TC nas teclas `1`–`9`.
- **Medidas:** distância, bidimensional, ângulo, Cobb, ROI elíptica e retangular (área, média, DP, mín/máx em HU),
  sonda de pixel, seta, polígono fechado e aberto (lados em leve curva), contador de vértebras; pontas ajustáveis. Painel de medidas com volume por elipsoide e cópia do texto para o laudo.
- **Lupa** e **sincronização** de rolagem, janela/nível e zoom entre viewports.
- **Calibração:** TC/RM, detector de RX/MG (sinalizada na tela) e regiões de ultrassom.
- **Laudo:** `Ctrl+C` copia a imagem com as medidas para colar no laudo ou em outro programa (e a medida selecionada; `Ctrl+V` cola em outra imagem ou quadro), e há exportação PNG/JPEG e visualizador de tags.
- **Vídeo:** cine da série e rotação do 3D exportados em MP4, GIF ou AVI (`Ctrl+Alt+E`).
- **Interface:** barra de ferramentas com ícones, ferramenta de rolar imagens (`R`), atalhos de teclado
  personalizáveis, ferramenta escolhida para cada botão do mouse e várias janelas sincronizadas (duas telas).
- **Configurações:** presets de janela editáveis, cache, lupa e comportamento (`Ctrl+,`).
- **Imagens-chave:** marcadas com `Ctrl+K`, na coluna das medidas, para copiar (uma ou em grade) ou arrastar para o laudo.
- **Protocolos de visualização:** layout e série de cada quadro por tipo de exame, configuráveis e aplicados ao abrir.
- **Hanging protocols:** mamografia em 4 incidências costas com costas (automático), mamografia atual × anterior,
  e comparação com exame anterior em TC/RM/RX com sincronização de rolagem.
- **RM:** mapa ADC da difusão; no dinâmico, curva de realce da ROI (tipo I, II ou III), subtração automática e mapas
  coloridos de pico, wash-in, washout e tipo de curva.
- **Volumetria de órgãos (fígado, baço, rins):** segmentação 3D com um clique, correção com pincel (também só em cortes-chave a cada
  10 mm, com Cavalieri), plano de ressecção e fígado remanescente futuro (% do total e do volume padrão de Vauthey); baço com índice
  esplênico e rins com volume relativo.
- **Lesões:** medição automática com um clique: volume, eixo longo × curto, craniocaudal e eixos 3D. No controle, a
  medida no mesmo lugar do exame anterior recebe o mesmo nome, com o valor anterior e a variação.
- **Reconstrução:** volume 3D (ossos, vasos, pele, MIP) na placa de vídeo quando houver, senão em todos os núcleos, MPR axial, coronal e sagital com cruz de navegação, MPR oblíquo em 3 planos (arrastar as linhas de referência), pivotar o plano no quadro em torno de um ponto clicado (`Shift+B`), e MIP/MinIP/média com espessura ajustável
  (também no plano de aquisição, para procurar nódulos).
- **Banco de exames:** histórico dos exames deste computador com busca por nome, ID, data e modalidade; importação
  de CD para o disco; gravação de CD/pendrive com DICOMDIR e visualizador; exportação anonimizada.
- **Rede DICOM:** recebe do PACS e das modalidades (C-STORE), consulta e baixa do PACS (C-FIND, C-MOVE ou C-GET),
  envia ao PACS e baixa sozinho o exame anterior do paciente para comparação.
  Veja [docs/rede-pacs.md](docs/rede-pacs.md).

![Mamografia atual × anterior](docs/img/mamografia-comparacao.png)

![MPR com MIP de 15 mm no coronal](docs/img/mpr.png)

![Banco de exames](docs/img/banco-de-exames.png)

## Documentação

| Documento | Conteúdo |
|---|---|
| [docs/compilar.md](docs/compilar.md) | Como compilar no Windows (e no Linux) e gerar o instalável |
| [docs/atalhos.md](docs/atalhos.md) | Mouse, teclado e ferramentas |
| [docs/rede-pacs.md](docs/rede-pacs.md) | Como ligar o Natila Dicom Viewer ao PACS do trabalho |
| [docs/licencas.md](docs/licencas.md) | Instalador, licenças com validade e Gerenciador de licenças |
| [docs/arquitetura.md](docs/arquitetura.md) | Organização do código e decisões técnicas |
| [docs/roadmap.md](docs/roadmap.md) | Próximas etapas, com checklist |
| [CHANGELOG.md](CHANGELOG.md) | Histórico de versões |

## Download rápido (Windows)

Cada envio ao GitHub compila o programa automaticamente. Para baixar, abra **Actions → Build → execução mais
recente → Artifacts → `LaudoViewer-windows`**, descompacte e execute `LaudoViewer.exe`. Não precisa instalar nada.

## Estrutura do repositório

```
src/core/     DICOM sem interface: indexação, decodificação, cache, banco de exames, rede, anonimização
src/ui/       janela principal, viewports, navegador de séries, medidas, banco de exames, configurações
src/main.cpp  ponto de entrada e tema
tests/        teste automatizado (Qt Test)
tools/        gerador de exames sintéticos para teste
docs/         documentação
```
