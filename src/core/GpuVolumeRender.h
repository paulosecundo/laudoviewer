#pragma once
#include <QImage>
#include <QString>
#include "VolumeRender.h"

// Renderização 3D na placa de vídeo (OpenGL 3.3): o mesmo ray casting de vr::render, num shader, desenhado fora da
// tela (framebuffer) e devolvido como imagem. O volume fica numa textura 3D de 16 bits (enviada uma vez por grade).
// Sem OpenGL 3.3 (driver antigo, área de trabalho remota, máquina virtual) available() = false e quem chama usa a CPU.
namespace vr::gpu {

bool available();
QString rendererName();    // ex.: "NVIDIA GeForce RTX 3060/PCIe/SSE2" (vazio se indisponível)
QString lastError();       // motivo da indisponibilidade

// Imagem nula se a GPU não puder renderizar (sem suporte, volume grande demais para a textura...)
QImage render(const GridPtr& grid, const Camera& cam, const Preset& preset, int width, int height,
              const RenderOptions& options);

// Libera a textura do volume (ex.: ao fechar a janela 3D)
void releaseGrid(const VolumeGrid* grid);

} // namespace vr::gpu
