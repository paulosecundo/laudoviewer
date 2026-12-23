#pragma once
#include <QImage>
#include <QString>
#include <memory>
#include <vector>
#include "OverlayTags.h"
#include "Vec3.h"

// Tabela de cores para mapas calculados (dinâmico de RM). None = escala de cinza.
// Hot: vermelho escuro → amarelo → branco; abaixo do início da janela mostra a anatomia.
// Diverging: vermelho (baixo) → amarelo → azul (alto). CurveType: 1 azul, 2 amarelo, 3 vermelho (sem janela).
enum class Colormap { None, Hot, Diverging, CurveType };

// Imagem decodificada (um quadro) com os metadados necessários para exibição e medidas.
struct LoadedImage {
    int width = 0, height = 0;
    bool isColor = false;
    std::vector<float> pixels;    // monocromática: valores de modalidade (ex.: HU na TC)
    QImage color;                 // colorida (US Doppler etc.): RGB888

    float minValue = 0, maxValue = 0;
    bool hasWindow = false;
    double windowCenter = 0, windowWidth = 0;
    double autoCenter = 0, autoWidth = 1;   // janela automática por percentis
    bool monochrome1 = false;

    bool hasSpacing = false;
    double spacingX = 1, spacingY = 1;      // mm por pixel (coluna, linha)
    QString spacingNote;                    // ex.: "detector" para RX sem calibração

    bool hasOrientation = false;
    Vec3 rowDir, colDir;
    bool hasPosition = false;
    Vec3 position;
    QString patientOrientation;             // fallback para RX/MG (ex.: "A\\F")

    double sliceThickness = 0;
    bool hasSliceLocation = false;
    double sliceLocation = 0;
    QString laterality, viewPosition, units, photometric;
    double frameTimeMs = 0;

    // Valores curtos das TAGS do arquivo (os mesmos para todos os quadros) e, no Enhanced, os de cada quadro
    std::shared_ptr<const overlaytags::TagMap> tags, frameTags;

    // Mapas coloridos: pixels sem valor (NaN) mostram a imagem de fundo (anatomia) em cinza
    Colormap colormap = Colormap::None;
    std::shared_ptr<const LoadedImage> underlay;

    size_t byteSize() const;
    bool contains(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height; }
    float valueAt(int x, int y) const { return pixels[static_cast<size_t>(y) * width + x]; }
};

using ImagePtr = std::shared_ptr<const LoadedImage>;
using FrameList = std::vector<ImagePtr>;

class ImageLoader {
public:
    // Decodifica todos os quadros de um arquivo.
    static std::shared_ptr<FrameList> loadFile(const QString& path, QString* error = nullptr);
};
