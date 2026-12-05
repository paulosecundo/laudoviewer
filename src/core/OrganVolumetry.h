#pragma once
#include <QString>
#include "LiverVolumetry.h"

// Volumetria de outros órgãos (baço e rins) com a mesma segmentação 3D da volumetria hepática: parâmetros padrão por
// órgão, eixos principais da máscara, índice esplênico e volume renal relativo.
namespace organ {

enum class Kind { Liver = 0, Spleen = 1, KidneyRight = 2, KidneyLeft = 3 };
constexpr int kKindCount = 4;

QString name(Kind k);    // "fígado", "baço", "rim direito", "rim esquerdo"
QString title(Kind k);   // com inicial maiúscula

struct Defaults {
    double separationMm = 5;   // abertura morfológica para separar órgãos vizinhos
    bool fillVessels = true;   // preencher buracos internos (vasos; nos rins, o seio renal)
};
Defaults defaults(Kind k);

// Eixos principais da máscara (análise de componentes principais 3D): comprimento ≥ largura ≥ espessura (mm)
struct Dimensions {
    bool valid = false;
    double lengthMm = 0, widthMm = 0, thicknessMm = 0;
};
Dimensions dimensions(const liver::Segmentation& seg);

// Índice esplênico = comprimento × largura × espessura (cm³); referência habitual 120 a 480 cm³
double splenicIndex(const Dimensions& d);
// Volume estimado pelo índice (Prassopoulos 1997): 30 + 0,58 × índice (mL)
double spleenVolumeFromIndex(double index);
// Esplenomegalia: volume > 314 mL (segmentação), índice > 480 cm³ ou comprimento > 13 cm
bool spleenEnlarged(double volumeMl, const Dimensions& d);

// Texto do laudo de um órgão que não é o fígado (o fígado tem o texto próprio na janela de volumetria)
QString reportText(Kind k, const liver::Segmentation& seg);
// Volume renal relativo (direito e esquerdo), vazio se faltar um dos rins
QString kidneySplitText(double rightMl, double leftMl);

} // namespace organ
