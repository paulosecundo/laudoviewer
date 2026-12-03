#pragma once
#include <QString>
#include <vector>
#include "DicomModel.h"

// Dinâmico com contraste (DCE): fases da mesma pilha de cortes e curva de realce de uma ROI.
namespace perfusion {

struct Phase {
    SeriesPtr series;
    double time = -1;   // horário médio de aquisição (s), -1 se desconhecido
};

// Séries do estudo que são fases do mesmo dinâmico da série ativa (incluída): mesma pilha de cortes, sem valor
// de b, sem subtrações nem séries calculadas. Ordenadas pelo horário (ou pela fase, ou pelo número da série).
std::vector<Phase> findPhases(const StudyInfo& study, const SeriesPtr& active);

struct CurvePoint {
    double time = -1;   // segundos desde a primeira fase (-1 se desconhecido)
    double mean = 0;    // média da ROI
};

enum class CurveType { Unknown, Persistent, Plateau, Washout };

struct Analysis {
    CurveType type = CurveType::Unknown;
    std::vector<double> enhancementPct;  // realce de cada fase em relação à primeira (%)
    int earlyIndex = -1;                 // fase de realce inicial (pico nos primeiros 2 min, ou 2ª/3ª fase)
    double initialPct = 0;               // realce inicial (%)
    double lateChangePct = 0;            // variação da última fase em relação à inicial (%)
    int peakIndex = -1;
    double peakPct = 0;
    QString initialRate() const;         // lento, médio, rápido
    QString typeName() const;            // "tipo III (washout)"...
    QString summary() const;             // frase para o laudo
};

// Classificação de Kuhl: após o realce inicial, subida > 10% = persistente (I), ±10% = platô (II),
// queda > 10% = washout (III). Precisa de pelo menos 3 fases e sinal basal positivo.
Analysis analyze(const std::vector<CurvePoint>& curve);

} // namespace perfusion
