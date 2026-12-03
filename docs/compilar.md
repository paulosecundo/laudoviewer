# Como compilar

## Opção 1: sem instalar nada (GitHub Actions)

Todo envio ao GitHub dispara o workflow [`build.yml`](../.github/workflows/build.yml), que:

1. compila no Windows (MSVC 2022 + Qt 6.8 + DCMTK via vcpkg) e no Linux;
2. roda os testes automáticos;
3. publica a pasta pronta para uso como artefato `LaudoViewer-windows` (em *Actions → execução → Artifacts*).

A primeira execução demora mais (de 20 a 40 min), porque o DCMTK é compilado do zero. As seguintes usam cache.

## Opção 2: compilar no seu Windows

### Pré-requisitos (uma vez só)

1. **Visual Studio 2022 Community** com a carga de trabalho *Desenvolvimento para desktop com C++*.
2. **Qt 6.8 ou mais novo**, pelo instalador online (qt.io): marque *MSVC 2022 64-bit*.
3. **vcpkg** (gerenciador de bibliotecas, usado para o DCMTK e o OpenJPEG; o `vcpkg.json` já lista os dois):
   ```bat
   git clone https://github.com/microsoft/vcpkg C:\vcpkg
   C:\vcpkg\bootstrap-vcpkg.bat
   ```
4. Variáveis de ambiente, ajustando a versão do Qt. Depois, abra um terminal novo:
   ```bat
   setx VCPKG_ROOT C:\vcpkg
   setx QT_DIR C:\Qt\6.8.3\msvc2022_64
   ```

### Compilar

No *Developer Command Prompt for VS 2022*, dentro da pasta do projeto:

```bat
cmake --preset windows-release
cmake --build --preset windows-release
cmake --install build\windows --config Release
```

O programa fica em `dist\` com as DLLs do Qt. Se o DCMTK vier com dicionário externo, copie o `dicom.dic` de
`build\windows\vcpkg_installed\x64-windows\share\dcmtk\` para junto do `.exe`. O programa procura esse arquivo
nessa pasta automaticamente.

Também dá para abrir a pasta direto no Visual Studio (*Arquivo → Abrir → Pasta*), que reconhece o
`CMakePresets.json`.

## Linux

```bash
sudo apt install qt6-base-dev libqt6sql6-sqlite libdcmtk-dev libnsl-dev libopenjp2-7-dev zlib1g-dev libgl-dev dcmtk cmake g++
cmake --preset linux
cmake --build build/linux -j
```

## Testes

```bash
QT_QPA_PLATFORM=offscreen ctest --test-dir build/linux --output-on-failure
```

- `ui_smoke`: gera uma TC sintética e verifica a ordenação dos cortes, os valores de HU, os codecs sem perdas,
  as medidas e a interface com cliques simulados.
- `features_test`: bidimensional, volume, painel de medidas, sincronismo de janela/zoom, lupa e configurações.
- `hanging_test`: incidências e espelhamento da mamografia, busca do exame anterior, série correspondente e
  sincronismo na comparação.

## Exames sintéticos para teste manual

```bash
pip install pydicom numpy
python tools/gen_test_data.py testdata
```

O script gera TC, RM, RX (MONOCHROME1), US (cine colorido) e MG, além de cópias da TC em JPEG lossless, JPEG-LS
e RLE, e exames anteriores (`ct_anterior`, `mg_anterior`) para testar a comparação. A pasta `testdata/` está no `.gitignore`.

Abrindo pela linha de comando:

```bat
LaudoViewer.exe testdata\ct testdata\mr --layout 1x2
LaudoViewer.exe testdata\mg testdata\mg_anterior --page 2
LaudoViewer.exe testdata\ct testdata\ct_anterior --compare
```
