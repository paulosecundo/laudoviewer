#pragma once
#include <QString>
#include <atomic>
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

// Subtração automática: cada fase pós-contraste menos a primeira (pré). Séries calculadas ("SUB fase k − fase 1"),
// com uid "subN:<uid da 1ª fase>", na ordem das fases.
std::vector<SeriesPtr> subtractions(const std::vector<Phase>& phases, QString* error = nullptr,
                                    std::atomic<int>* progress = nullptr);

// Mapas paramétricos coloridos, pixel a pixel, com a mesma regra da curva da ROI (analyze), sobre a anatomia da
// fase inicial:
//  - pico de realce (%), wash-in (realce inicial, %): tabela "Hot", janela 0–200%;
//  - washout (variação tardia, %): vermelho = queda, azul = subida, janela −30% a +30%;
//  - tipo de curva: I azul, II amarelo, III vermelho.
// Fundo (sinal da 1ª fase abaixo de 5% do percentil 99) e pixels com pico < 10% ficam sem valor (NaN);
// washout e tipo só onde o realce inicial é ≥ minInitialPct. Uids "dce-pico:", "dce-washin:", "dce-washout:",
// "dce-tipo:" + uid da 1ª fase.
std::vector<SeriesPtr> parametricMaps(const std::vector<Phase>& phases, QString* error = nullptr,
                                      std::atomic<int>* progress = nullptr, double minInitialPct = 50);

// Para uma série calculada (subtração ou mapa), o uid da 1ª fase de origem; vazio se não for uma delas.
QString derivedSourceUid(const QString& seriesUid);

} // namespace perfusion
