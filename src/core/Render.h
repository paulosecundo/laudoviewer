#pragma once
#include <QImage>
#include "ImageLoader.h"

namespace render {

// Aplica janela/nível (e inversão) e gera uma imagem de 8 bits para exibição.
QImage applyWindow(const LoadedImage& img, double center, double width, bool invert);

// Miniatura para o navegador de séries.
QImage thumbnail(const LoadedImage& img, int size);

} // namespace render
