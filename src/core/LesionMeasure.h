#pragma once
#include <QLineF>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <limits>
#include <vector>
#include "Mpr.h"

// Medição automática de lesões (TC/RM): a partir de um clique no centro da lesão, segmenta em 3D por crescimento
// de região com limiar na metade do contraste entre a lesão e o tecido em volta (estimado por raios a partir da
// semente), limitado a uma esfera de diâmetro máximo. Mede volume, eixo longo e eixo curto perpendicular no corte
// axial de maior diâmetro (RECIST/OMS), extensão craniocaudal e os três diâmetros ortogonais principais (3D).
namespace lesion {

struct Params {
    Vec3 seed;                   // ponto dentro da lesão (coordenadas do paciente, mm)
    double maxDiameterMm = 80;   // a lesão precisa caber nesta esfera
    double tolerance = 0;        // 0 = automático (edgeFraction do contraste); senão |valor − centro| ≤ tolerance
    double edgeFraction = 0.5;   // borda automática: fração do contraste (maior = lesão maior; 0,2 a 0,8)
    // Sinal de referência da lesão (média esperada, ex. HU): NaN = automático (mediana em ~3 mm do ponto). Ajuste fino
    // quando o centro clicado não representa bem a lesão (necrose, calcificação, realce heterogêneo).
    double referenceValue = std::numeric_limits<double>::quiet_NaN();
};

struct Result {
    bool ok = false;
    QString error;
    double volumeMl = 0;
    double meanValue = 0;              // valor médio dentro da lesão (HU na TC)
    double center = 0, tolerance = 0;  // sinal de referência usado e tolerância
    double measuredCenter = 0;         // mediana medida em volta do ponto (referência automática)
    bool manualReference = false;      // a referência foi escolhida pelo usuário
    double contrast = 0;               // diferença estimada entre a lesão e o tecido em volta
    int bestSlice = -1;                // corte do volume com o maior eixo longo
    int firstSlice = -1, lastSlice = -1;
    QPointF longA, longB, shortA, shortB;   // em pixels do corte bestSlice (pixel i ocupa [i, i+1])
    double longMm = 0, shortMm = 0;
    double ccMm = 0;                   // extensão craniocaudal (ao longo da normal dos cortes)
    double axesMm[3] = {0, 0, 0};      // diâmetros ortogonais principais, do maior para o menor
    Vec3 axes[3];                      // direções correspondentes
    int voxels = 0;
    std::vector<QLineF> outline;       // contorno no corte bestSlice (bordas dos pixels)
    bool touchesLimit = false;         // a região encostou na esfera limite (lesão maior ou mal definida)
};

Result measure(const Volume& vol, const Params& p);

// Linhas de resumo (volume, eixos, craniocaudal, 3D, densidade). unit = "HU" na TC, vazio nos demais.
QStringList describe(const Result& r, const QString& unit);

// Maior distância entre pontos (mm, com espaçamento sx/sy) e os extremos; usado também nos testes
double longestDiameter(const std::vector<QPointF>& pts, double sx, double sy, QPointF* a, QPointF* b);

} // namespace lesion
