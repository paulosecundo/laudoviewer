# LaudoViewer: notas para o assistente

Visualizador DICOM em C++17 / Qt 6 Widgets / DCMTK. Plataforma-alvo: **Windows** (MSVC). O desenvolvimento e os
testes também rodam em Linux.

## Comandos

```bash
cmake --preset linux && cmake --build build/linux -j4
QT_QPA_PLATFORM=offscreen build/linux/ui_smoke            # testes
python3 tools/gen_test_data.py testdata                   # exames sintéticos
QT_QPA_PLATFORM=offscreen build/linux/LaudoViewer testdata/ct --screenshot out.png   # captura de tela
```

Dependências no Ubuntu: `qt6-base-dev libqt6sql6-sqlite libdcmtk-dev libnsl-dev libopenjp2-7-dev zlib1g-dev libgl-dev` (e `dcmtk` para os testes de rede, que usam o mini-PACS `dcmqrscp`); para os dados de teste, `pip install pydicom numpy`.

## Convenções

- Interface, mensagens, comentários e documentação em **português do Brasil**. Identificadores de código em inglês.
- Datas exibidas como DD/MM/AAAA e números com vírgula decimal (`QLocale(Portuguese, Brazil)`).
- `src/core` não pode depender de QtWidgets.
- Toda funcionalidade nova com teste em `tests/` quando for verificável sem interação humana.
- Atualize `docs/roadmap.md`, `docs/atalhos.md` e `CHANGELOG.md` junto com cada funcionalidade.
- Formatação: `.clang-format` na raiz.
