#pragma once
#include <QImage>
#include "ImageLoader.h"

namespace render {

// Aplica janela/nível (e inversão) e gera uma imagem de 8 bits para exibição.
QImage applyWindow(const LoadedImage& img, double center, double width, bool invert);

// Cor de uma tabela: t de 0 a 1 (Hot, Diverging) ou o próprio valor 1, 2, 3 (CurveType).
QRgb colormapColor(Colormap map, double t);

// Miniatura para o navegador de séries.
QImage thumbnail(const LoadedImage& img, int size);

} // namespace render
