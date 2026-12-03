#pragma once
#include <QString>
#include <vector>
#include "DicomUtils.h"
#include "Vec3.h"

// Enhanced CT/MR/PET e outros objetos multiframe modernos: a geometria, o rescale e a janela de cada quadro ficam
// em "functional groups" (Shared = comum a todos; Per-frame = de cada quadro), e não no nível principal.
struct FrameInfo {
    bool hasPosition = false;
    Vec3 position;
    bool hasOrientation = false;
    Vec3 rowDir, colDir;
    bool hasSpacing = false;
    double spacingX = 1, spacingY = 1;
    double sliceThickness = 0;
    bool hasRescale = false;
    double slope = 1, intercept = 0;
    bool hasWindow = false;
    double windowCenter = 0, windowWidth = 0;
    int temporalIndex = 0;       // fase dinâmica
    QString stackId;
    double bValue = -1;          // difusão
    double echoTime = -1;        // multieco

    // Quadros com a mesma chave formam uma pilha (mesma orientação, fase, b e eco)
    QString groupKey() const;
    // Descrição curta da pilha (ex.: "fase 2", "b = 1000", "TE 12 ms"); vazia se não houver diferença
    QString groupLabel() const;
};

namespace enhanced {

// Lê os functional groups. false se o arquivo não tiver Per-frame Functional Groups.
bool readFrames(DcmItem* dataset, std::vector<FrameInfo>& frames);

} // namespace enhanced
