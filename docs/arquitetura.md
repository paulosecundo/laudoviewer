# Arquitetura

## Visão geral

```
┌──────────────────────────── src/ui ─────────────────────────────┐
│ MainWindow ─ menus, layouts, sincronização, abertura de arquivos│
│   ├─ SeriesBrowser ─ árvore estudo/série + miniaturas           │
│   ├─ Viewport (×9) ─ desenho 2D, mouse, medidas, sobreposições  │
│   ├─ MeasurementPanel ─ lista de medidas, volume, texto do laudo │
│   ├─ StudyBrowser ─ banco de exames, importação, PACS            │
│   ├─ SettingsDialog ─ configurações                             │
│   ├─ Volume3DWindow ─ janela do volume 3D                       │
│   ├─ EnhancementCurveDialog ─ curva de realce                   │
│   ├─ ShortcutDialog ─ atalhos; Icons ─ ícones vetoriais         │
│   └─ TagDialog ─ tags DICOM                                     │
│ Measurement ─ tipos de medida, cálculos (mm, °, estatística ROI)│
└───────────────────────────────┬─────────────────────────────────┘
┌──────────────────────────── src/core ───────────────────────────┐
│ DicomIndexer ─ varre arquivos, lê só cabeçalho, agrupa e ordena │
│ ImageLoader  ─ decodifica pixels (DCMTK) → valores de modalidade│
│ Jpeg2000     ─ JPEG 2000 com OpenJPEG (quadros encapsulados)    │
│ EnhancedFrames ─ functional groups do Enhanced CT/MR (por quadro)│
│ ImageCache   ─ cache LRU thread-safe + pré-carga em 2º plano    │
│ Render       ─ janela/nível → imagem de 8 bits                  │
│ DicomUtils   ─ codecs, conjuntos de caracteres, datas           │
│ HangingProtocol ─ páginas de exibição, mamografia, anterior     │
│ Settings     ─ preferências do usuário (QSettings / registro)   │
│ StudyDatabase ─ banco SQLite + biblioteca de arquivos           │
│ DicomNetwork ─ C-ECHO, C-FIND, C-MOVE/C-GET e servidor C-STORE  │
│ Anonymizer   ─ cópias anonimizadas                              │
│ MediaExporter ─ CD/pendrive: pasta DICOM, DICOMDIR, visualizador │
│ Mpr          ─ volume, MPR (também oblíquo), MIP/MinIP/média    │
│ MrMetadata   ─ valor de b, horário, fase; mesma pilha de cortes  │
│ Diffusion    ─ mapa ADC                                         │
│ Perfusion    ─ fases do dinâmico, curva, subtração, mapas        │
│ DerivedImages ─ imagens calculadas em memória (caminho calc:)   │
│ ZipArchive   ─ extrai exames .zip para pasta temporária          │
│ VolumeRender ─ 3D: grade reamostrada, ray casting, presets      │
│ GpuVolumeRender ─ o mesmo ray casting em OpenGL 3.3 (GPU)       │
│ LiverVolumetry ─ segmentação 3D do fígado, plano de ressecção   │
└─────────────────────────────────────────────────────────────────┘
```

`src/core` não depende de widgets: pode ser reaproveitado no futuro por um servidor DICOM, por exemplo.

## Decisões

| Tema | Decisão | Motivo |
|---|---|---|
| Biblioteca DICOM | DCMTK | Madura, completa (rede, codecs, SR), licença BSD |
| Interface | Qt 6 Widgets | Nativa no Windows, rápida, multiplataforma |
| Desenho 2D | QPainter + LUT própria | Simples e rápido; MPR e 3D também são próprios (sem VTK) |
| Valores de pixel | `float` após a transformação de modalidade | HU exato nas ROIs, inclusive com slope fracionário |
| Leitura | cabeçalho na indexação, pixels sob demanda | Abre CDs grandes em segundos |
| Cache | LRU de 2 GB por arquivo, com pré-carga a partir do corte atual | Rolagem fluida sem estourar a memória |
| Ordenação dos cortes | posição projetada na normal do plano, no sentido do InstanceNumber | Robusto a numeração invertida |
| Duplicatas | SOP Instance UID | Mesmo exame aberto do CD e do disco |
| Texto | ISO_IR 192 → UTF-8. Outros → Latin-1 | Equipamentos no Brasil usam ISO_IR 100 |
| Calibração | PixelSpacing > ImagerPixelSpacing (aviso) > regiões de US | Mostra ao usuário a origem da medida |
| Medidas | coordenadas de pixel da imagem, guardadas por arquivo#quadro | Independem de zoom e rotação e aparecem em qualquer viewport |
| Banco | SQLite (Qt Sql), uma conexão por thread, escrita serializada | Sem servidor para instalar; a biblioteca pode ser copiada inteira |
| Biblioteca | `Paciente/AAAAMMDD_hash/Snnnn/SOP.dcm`, caminhos relativos no banco | Pasta legível no Explorer e portátil (HD externo) |
| Rede | `DcmSCU` e `DcmSCP` do DCMTK; o servidor roda numa `QThread` | Testado contra o `dcmqrscp` do próprio DCMTK |
| Recebimento | aceita só sintaxes que o programa abre (inclui JPEG 2000; HTJ2K se o DCMTK conhecer) | O remetente converte ou avisa, em vez de chegar imagem que não abre |
| JPEG 2000 | quadros extraídos do Pixel Data encapsulado e decodificados com o OpenJPEG | O DCMTK livre não traz esse codec; os arquivos ficam guardados como chegaram |
| Processamento | cálculos pesados (indexação, MPR, mapas, segmentação, 3D na CPU) em paralelo com QtConcurrent | Usa todos os núcleos sem bloquear a interface |
| 3D na GPU | ray casting em shader OpenGL 3.3, fora da tela, com textura 3D de 16 bits; mesma tabela da CPU | Rápido em placas de vídeo; sem OpenGL 3.3, volta para a CPU automaticamente com a mesma imagem |
| Volumetria | crescimento de região + abertura por reconstrução (transformada de distância exata, mm reais) | Separa órgãos vizinhos por pontes finas sem depender de IA; máscara na grade dos cortes originais |
| Mapas coloridos | `LoadedImage` com tabela de cores e imagem de fundo; pixel sem valor = NaN | Um só caminho de desenho e medida: a ROI ignora o NaN e o fundo mostra a anatomia |

## Fluxo ao abrir uma pasta

1. `MainWindow::loadPaths` roda `DicomIndexer` em segundo plano (QtConcurrent), com barra de progresso.
2. Os estudos são mesclados aos já abertos, e a lista de séries é atualizada (as miniaturas são geradas em
   segundo plano).
3. As séries do primeiro estudo são distribuídas pelos viewports visíveis.
4. Cada `Viewport::setSeries` carrega o corte atual pelo `ImageCache` e dispara a pré-carga da série.

## Hanging protocols

`src/core/HangingProtocol` produz **páginas** (`HangingPage`): número de linhas × colunas e, para cada viewport,
estudo, série, espelhamento, alinhamento e legenda. A `MainWindow` só aplica a página. Assim os protocolos são
testáveis sem interface e, no futuro, poderão vir de um arquivo de configuração.

- **Mamografia:** cada incidência vira uma série virtual de uma imagem. A mama direita é espelhada para deixar a
  parede torácica à direita e encostada na borda direita do viewport; a esquerda, o contrário. O lado da parede
  vem do `PatientOrientation` ou, na falta dele, da borda com mais tecido.
- **Exame anterior:** mesmo PatientID (ou nome), data anterior, mais recente. A série correspondente é escolhida
  por pontuação: modalidade, plano paralelo, semelhança da descrição, região e número de imagens.

## Sincronização e linhas de referência

- **Rolagem sincronizada:** séries com o mesmo *Frame of Reference UID* e planos paralelos vão para o corte mais
  próximo da posição 3D do viewport que mudou.
- **Entre exames diferentes** (sem referência comum): ao comparar ou religar a sincronização, guarda-se o
  deslocamento atual ao longo da normal entre cada par de séries paralelas, e a rolagem passa a respeitá-lo.
- **Linhas de referência:** a interseção do plano de cada outro viewport com o plano atual é calculada em
  coordenadas de pixel (`a·u + b·v + c = 0`) e recortada aos limites da imagem.

## Banco de exames e rede

- `StudyDatabase` guarda estudos, séries e instâncias. A importação lê só o cabeçalho, copia o arquivo (ou guarda o
  caminho original) e registra. A busca por nome usa uma coluna normalizada (maiúsculas, sem acentos).
- Cada thread abre a própria conexão SQLite. Threads de trabalho chamam `releaseThreadConnection()` ao terminar.
- `StoreServer` (C-STORE SCP) grava cada imagem recebida com `StudyDatabase::storeDataset` e avisa a interface por
  sinal ao fim de cada associação. O laço confere o pedido de parada a cada 1 s.
- `dicomnet::sendFiles` usa o `DcmStorageSCU` do DCMTK, que negocia os contextos e abre várias associações se
  houver mais de 128 tipos de imagem.
- A busca do exame anterior (`MainWindow::fetchPriorFor`) roda depois de cada abertura feita pelo usuário (não
  depois de abrir o próprio anterior) e procura cada estudo uma vez por sessão.
- `dicomnet::retrieveStudy` usa C-MOVE (o PACS conecta de volta no `StoreServer`) ou C-GET (as imagens vêm na mesma
  associação e são gravadas direto no banco).

## Reconstrução (MPR)

- `mpr::buildVolume` junta os cortes decodificados da série (sem copiar pixels) e os ordena pela posição ao longo da
  normal. A amostragem trilinear trabalha em coordenadas do paciente e usa a origem de cada corte, o que trata
  espaçamento irregular e gantry inclinado.
- Cada plano reconstruído é uma **série virtual**: as imagens têm caminho `mpr:<volume>:<plano>:<modo>:<espessura>:<n>`
  e orientação/posição DICOM. O `ImageCache` reconhece o prefixo e chama `mpr::render`. Assim o `Viewport`, as
  medidas, o sincronismo e as linhas de referência funcionam sem código específico.
- Planos axial/coronal/sagital seguem os eixos do paciente (funcionam com aquisições oblíquas); o "plano original"
  segue os eixos da aquisição e, com espessura zero, reproduz exatamente as imagens adquiridas.
- Os volumes mantêm referência às imagens decodificadas; essa memória fica fora do limite do cache enquanto o volume
  existir.
