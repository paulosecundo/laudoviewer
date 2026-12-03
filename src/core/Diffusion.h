#pragma once
#include <QString>
#include <atomic>
#include <vector>
#include "DicomModel.h"

// Difusão: mapa ADC a partir de séries com valores de b diferentes e a mesma pilha de cortes.
namespace diffusion {

struct BSeries {
    SeriesPtr series;
    double b = 0;
};

// Séries do estudo que formam um conjunto de difusão com a série ativa (incluída): mesma pilha de cortes e valor
// de b uniforme e conhecido. Ordenadas por b. Vazio se não houver pelo menos dois valores de b diferentes.
std::vector<BSeries> findBSeries(const StudyInfo& study, const SeriesPtr& active);

// Ajuste log-linear por pixel (ln S = ln S0 − b · ADC, mínimos quadrados com todos os valores de b).
// Resultado em 10⁻⁶ mm²/s; pixels de fundo (sinal no menor b abaixo de 5% do percentil 99) ficam em 0.
// A série devolvida aponta para imagens calculadas (ImageCache, caminho "calc:").
SeriesPtr computeAdc(const std::vector<BSeries>& set, QString* error = nullptr, std::atomic<int>* progress = nullptr);

// Unidade exibida nas medidas do mapa
QString adcUnits();

} // namespace diffusion
