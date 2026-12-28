#pragma once
#include <QString>

// Calculadoras dos sistemas de classificação radiológica. Funções puras: recebem os achados e devolvem a categoria,
// o risco, a conduta sugerida e uma frase pronta para o laudo. Seguem as publicações citadas em cada função; o
// radiologista confere e decide (o Natila Dicom Viewer não é dispositivo médico).
namespace calc {

struct Result {
    QString category;        // "Lung-RADS 4A", "TR4", "Bosniak IIF"...
    QString risk;            // probabilidade de malignidade / descrição do risco
    QString recommendation;  // conduta sugerida
    QString reportText;      // frase para o laudo
    bool valid = true;       // false: dados insuficientes (category explica)
};

// ---------- Fleischner 2017 (nódulo pulmonar incidental, ≥ 35 anos, fora de rastreamento) ----------
enum class NoduleType { Solid, GroundGlass, PartSolid };
struct FleischnerInput {
    NoduleType type = NoduleType::Solid;
    double sizeMm = 0;          // média do maior e do menor eixo
    double solidMm = 0;         // componente sólido (parcialmente sólido)
    bool multiple = false;
    bool highRisk = false;      // tabagismo, exposição, história familiar, morfologia suspeita, lobo superior...
};
Result fleischner(const FleischnerInput& in);

// ---------- Lung-RADS v2022 (rastreamento com TC de baixa dose) ----------
enum class ScreenStatus { Baseline, New, Growing, Stable };
struct LungRadsInput {
    NoduleType type = NoduleType::Solid;
    double sizeMm = 0;          // diâmetro médio, uma casa decimal
    double solidMm = 0;         // componente sólido (parcialmente sólido)
    ScreenStatus status = ScreenStatus::Baseline;
    bool benignFeatures = false;    // calcificação benigna ou gordura
    bool juxtapleural = false;      // perifissural/justapleural sólido < 10 mm, liso, ovalado/triangular
    bool noNodules = false;
    bool incomplete = false;        // categoria 0
    bool suspiciousFeatures = false;// 4X
    bool significantOther = false;  // modificador S
    bool endobronchialProximal = false; // nódulo endobrônquico segmentar ou mais proximal (4A)
};
Result lungRads(const LungRadsInput& in);

// ---------- ACR TI-RADS 2017 ----------
enum class TrComposition { Cystic, Spongiform, Mixed, Solid };
enum class TrEcho { Anechoic, HyperIso, Hypo, VeryHypo };
enum class TrMargin { Smooth, IllDefined, Lobulated, Extrathyroidal };
struct TiradsInput {
    TrComposition composition = TrComposition::Solid;
    TrEcho echo = TrEcho::Hypo;
    bool tallerThanWide = false;
    TrMargin margin = TrMargin::Smooth;
    bool macrocalc = false, rimCalc = false, punctate = false;   // focos ecogênicos (somam)
    double sizeMm = 0;   // maior dimensão
};
int tiradsPoints(const TiradsInput& in);
Result tirads(const TiradsInput& in);

// ---------- Bosniak 2019 (massas renais císticas, TC/RM) ----------
enum class BosniakKind {
    Cystic,            // avaliar parede, septos e nódulos
    HomogeneousSimple, // fluido simples (-9 a 20 UH / igual ao líquor na RM): I
    Hyperattenuating,  // ≥ 70 UH sem contraste, homogênea: II
    NonEnhancingHigh,  // > 20 UH sem realce em protocolo renal: II
    PortalLow,         // 21 a 30 UH na fase portal, homogênea: II
    TooSmall,          // pequena demais para caracterizar: II
    MrT1Bright,        // RM: T1 homogeneamente muito hiperintensa: II
    MrT1Heterogeneous  // RM: T1 com saturação de gordura heterogeneamente hiperintensa: IIF
};
struct BosniakInput {
    BosniakKind kind = BosniakKind::Cystic;
    int wallMm = 2;          // espessura da parede com realce
    int septa = 0;           // número de septos com realce
    int septaMm = 2;         // espessura máxima dos septos
    bool irregular = false;  // parede/septo irregular (protrusão convexa ≤ 3 mm, margens obtusas)
    bool nodule = false;     // nódulo com realce (≥ 4 mm obtuso ou qualquer tamanho com margem aguda)
};
Result bosniak(const BosniakInput& in);

// ---------- ACR BI-RADS 5ª edição ----------
struct BiradsInput {
    QString category = QStringLiteral("2");   // 0, 1, 2, 3, 4A, 4B, 4C, 5, 6
    QChar density = QLatin1Char('b');         // a-d; ' ' = não informar (US/RM)
    QString modality = QStringLiteral("MG");  // MG, US, RM
};
Result birads(const BiradsInput& in);

// ---------- LI-RADS TC/RM v2018 ----------
struct LiradsInput {
    double sizeMm = 0;
    bool aphe = false;       // hiper-realce arterial não periférico
    bool washout = false;    // "washout" não periférico
    bool capsule = false;    // cápsula com realce
    bool growth = false;     // crescimento limiar (≥ 50% em ≤ 6 meses)
    bool ancillaryMalignancy = false;   // achados auxiliares a favor de malignidade
    bool ancillaryBenign = false;       // achados auxiliares a favor de benignidade
    bool lrM = false;        // provável/definitivamente maligno, não específico de CHC
    bool tumorInVein = false;
};
Result lirads(const LiradsInput& in);

// ---------- PI-RADS v2.1 ----------
enum class ProstateZone { Peripheral, Transition };
struct PiradsInput {
    ProstateZone zone = ProstateZone::Peripheral;
    int t2 = 1;          // 1-5
    int dwi = 1;         // 1-5
    bool dcePositive = false;
};
Result pirads(const PiradsInput& in);

// ---------- O-RADS US v2022 ----------
enum class OradsLesion {
    NormalFollicle,       // folículo ou corpo lúteo ≤ 3 cm (pré-menopausa): O-RADS 1
    SimpleCyst,
    ClassicBenign,        // hemorrágico, dermoide, endometrioma típicos; paraovariano, inclusão peritoneal, hidrossalpinge
    UniBiSmooth,          // uni ou bilocular, parede lisa, sem componente sólido (não simples)
    UniIrregular,         // unilocular com parede interna irregular (< 3 mm)
    MultiSmooth,          // multilocular, parede e septos lisos, sem sólido
    MultiIrregular,       // multilocular com parede interna/septo irregular
    UniSolid,             // unilocular com componente sólido
    BiMultiSolid,         // bi ou multilocular com componente sólido
    SolidSmooth,
    SolidIrregular
};
struct OradsInput {
    OradsLesion lesion = OradsLesion::SimpleCyst;
    double sizeCm = 0;
    int colorScore = 1;       // 1-4
    int papillary = 0;        // projeções papilares (unilocular com sólido)
    bool postmenopausal = false;
    bool ascitesOrNodules = false;   // ascite e/ou nódulos peritoneais
};
Result orads(const OradsInput& in);

// ---------- Washout adrenal (TC: sem contraste, portal ~60-70 s e tardia de 15 min) ----------
struct WashoutInput {
    bool hasUnenhanced = true;
    double unenhancedHu = 0;
    double portalHu = 0;
    double delayedHu = 0;
};
double absoluteWashout(double unenhanced, double portal, double delayed);   // %; NaN se não calculável
double relativeWashout(double portal, double delayed);                     // %
Result adrenalWashout(const WashoutInput& in);

} // namespace calc
