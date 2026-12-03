# LaudoViewer

Visualizador DICOM offline para laudo, em C++17 com Qt 6 e DCMTK. É inspirado no fluxo de trabalho do RadiAnt.

> **Uso pessoal.** O programa não é dispositivo médico registrado. Valide medidas e valores de HU comparando com um
> visualizador certificado e use monitor calibrado (DICOM GSDF) para laudar.

## O que já funciona (v0.1)

| Área | Recursos |
|---|---|
| Abertura | Pasta, CD/DVD (varre subpastas e ignora o DICOMDIR), arquivos avulsos, arrastar e soltar do Explorer, linha de comando. Remove imagens duplicadas pelo SOP Instance UID. |
| Formatos | Não comprimido, JPEG (baseline e lossless), JPEG-LS e RLE. Monocromático 8/16 bits, MONOCHROME1, RGB/YBR (US e Doppler) e multiframe (cine de US). |
| Navegação | Lista de estudos e séries com miniaturas, layouts de 1×1 a 3×3, duplo clique para maximizar o viewport, rolagem, cine com quadros/s do DICOM, sincronização de rolagem entre séries paralelas, linhas de referência entre planos (axial/coronal/sagital). |
| Imagem | Janela/nível pelo mouse, janela do DICOM ou automática (percentis), 9 presets de TC, inverter, girar, espelhar, zoom e pan. Pixel não quadrado corrigido. |
| Medidas | Distância, ângulo, ângulo de Cobb, ROI elíptica e retangular (área, média, DP, mín/máx em HU), sonda de pixel, seta. |
| Calibração | PixelSpacing, ImagerPixelSpacing (RX/MG, sinalizado como "detector") e regiões de ultrassom. |
| Sobreposições | Paciente, idade, datas no formato brasileiro, série, imagem n/N, espessura, posição, lateralidade e incidência, letras de orientação (com rotação e espelhamento), régua em cm. |
| Outros | Visualizador de tags com filtro, exportar PNG/JPEG, copiar imagem (Ctrl+C) para colar no laudo, nomes com acento (ISO_IR 100 e UTF-8). |

## Mouse e atalhos

| | |
|---|---|
| Botão esquerdo | ferramenta ativa (padrão: janela/nível) |
| Shift + esquerdo | janela/nível em qualquer ferramenta |
| Botão do meio / direito | mover / zoom |
| Roda / Ctrl + roda | rolar cortes / zoom |
| `W` `P` `Z` | janela/nível, mover, zoom |
| `D` `A` `C` | distância, ângulo, Cobb |
| `E` `B` `X` `S` | elipse, retângulo, sonda, seta |
| `0` / `1`–`9` | janela original / presets de TC (cérebro, AVC, partes moles, pulmão, mediastino, osso, fígado, angio, temporal) |
| `I` `R` `H` `V` `.` `,` | inverter, restaurar, espelhar H/V, girar |
| `Espaço`, `+` `-` | cine e velocidade |
| `Del` / `Ctrl+Del` / `Esc` | apaga a medida sob o cursor / apaga todas / cancela |
| `F` · `F11` · `T` · `Ctrl+L` | maximizar viewport · tela cheia · tags · sincronizar |
| `Ctrl+O` · `Ctrl+C` · `Ctrl+E` | abrir pasta · copiar imagem · exportar |

## Compilar no Windows

Pré-requisitos (uma vez só):

1. **Visual Studio 2022 Community** com a carga de trabalho "Desenvolvimento para desktop com C++".
2. **Qt 6.8 ou mais novo**, pelo instalador online (qt.io): marque *MSVC 2022 64-bit*.
3. **vcpkg** (para o DCMTK):
   ```bat
   git clone https://github.com/microsoft/vcpkg C:\vcpkg
   C:\vcpkg\bootstrap-vcpkg.bat
   ```
4. Variáveis de ambiente, ajustando a versão do Qt:
   ```bat
   setx VCPKG_ROOT C:\vcpkg
   setx QT_DIR C:\Qt\6.8.3\msvc2022_64
   ```

Compilar e gerar a pasta para distribuir, no "Developer Command Prompt for VS 2022":

```bat
cmake --preset windows-release
cmake --build --preset windows-release
cmake --install build\windows --config Release
```

O executável fica em `dist\` com as DLLs do Qt. Se o DCMTK vier com dicionário externo, copie o `dicom.dic` de
`build\windows\vcpkg_installed\x64-windows\share\dcmtk\` para junto do `.exe`. O programa procura esse arquivo
nessa pasta automaticamente.

**Alternativa sem instalar nada:** envie o projeto para um repositório no GitHub. O workflow
`.github/workflows/windows.yml` compila, testa e disponibiliza o `.exe` pronto em *Actions → Artifacts*.

Também dá para abrir a pasta direto no Visual Studio ("Abrir pasta"), que reconhece o `CMakePresets.json`.

## Compilar no Linux

```bash
sudo apt install qt6-base-dev libdcmtk-dev libnsl-dev cmake g++
cmake --preset linux && cmake --build build/linux -j
QT_QPA_PLATFORM=offscreen build/linux/ui_smoke   # testes
```

## Dados de teste

`tools/gen_test_data.py` gera exames sintéticos de TC, RM, RX (MONOCHROME1), US (cine colorido) e MG, além de
cópias da TC em JPEG lossless, JPEG-LS e RLE:

```bash
pip install pydicom numpy
python tools/gen_test_data.py testdata
```

## Estrutura

```
src/core/   leitura DICOM (indexador, decodificação, cache LRU, janelamento) — sem interface
src/ui/     janela principal, viewports, navegador de séries, medidas, tags
tests/      teste automatizado (gera TC sintética, valida ordenação, HU, codecs, medidas e interface)
tools/      gerador de dados de teste
```

## Próximas etapas sugeridas

1. **Fluxo de laudo:** hanging protocols (mamografia 4 imagens espelhadas, comparação com exame anterior),
   sincronização de janela e zoom, configurações (presets e atalhos editáveis, tamanho do cache), lupa.
2. **Banco local:** SQLite com histórico de estudos, busca e importação/cópia de CD para o disco.
3. **Rede DICOM:** receber do PACS (C-STORE SCP) e consultar/baixar (C-FIND/C-MOVE) com o DCMTK `dcmnet`.
4. **MPR / 3D (VTK):** MPR ortogonal, oblíquo e curvo, MIP/MinIP com slab espesso, renderização de volume.
5. **Modalidades:** JPEG 2000/HTJ2K (OpenJPEG), multiframe avançado (Enhanced CT/MR), mapas ADC, curvas de
   realce, SUV para PET.
6. **Laudo:** modelos com macros, calculadoras (BI-RADS, TI-RADS, LI-RADS, PI-RADS, Lung-RADS, Fleischner,
   Bosniak, O-RADS), medidas enviadas ao texto, imagens-chave, PDF, ditado por voz offline (whisper.cpp).
