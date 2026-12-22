#pragma once
#include <QString>
#include <memory>
#include "ImageLoader.h"

// Imagens calculadas pelo programa (mapa ADC...), guardadas em memória e servidas pelo ImageCache pelo caminho
// "calc:<n>". Não somem com a limpeza do cache.
namespace derived {

QString add(const ImagePtr& image);
ImagePtr get(const QString& path);
void replace(const QString& path, const ImagePtr& image);   // mesma chave, imagem refeita (tirar também do ImageCache)
bool isDerivedPath(const QString& path);
std::shared_ptr<FrameList> load(const QString& path, QString* error = nullptr);

} // namespace derived
