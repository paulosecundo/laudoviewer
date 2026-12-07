#pragma once
#include <QString>
#include <QVector>
#include <vector>
#include "DicomModel.h"

// Separação manual de sequências agrupadas numa série só: difusão com vários valores de b, em fase / fora de fase,
// água/gordura (Dixon), multieco, dinâmico, localizador em 3 planos... Cada grupo vira uma série própria com as mesmas
// imagens (nada é gravado em disco).
namespace seriessplit {

enum class Criterion {
    Auto,          // o primeiro critério que separa, na ordem abaixo
    Orientation,   // plano de cada imagem (localizador em 3 planos)
    BValue,        // valor de b (difusão)
    ImageType,     // tipo de imagem: em fase / fora de fase, água / gordura, magnitude / fase, ADC...
    EchoTime,      // TE (em fase / fora de fase sem ImageType, multieco)
    Temporal,      // fase dinâmica (TemporalPositionIdentifier)
    Repetition     // n-ésima imagem de cada posição, na ordem do horário (dinâmico sem fase marcada)
};

QString criterionName(Criterion c);   // "valor de b", "tipo de imagem"...

// Critérios que separam esta série em 2 grupos ou mais (na ordem de preferência)
QVector<Criterion> available(const SeriesInfo& s);

// Sub-séries (2 ou mais) ou vazio se o critério não separar. used: critério aplicado (útil com Auto).
// UIDs: "<uid da série>.s<letra do critério><n>" (ex.: ".sb2") (sem ":", são imagens de arquivo comuns: exportar, protocolos etc. continuam valendo)
std::vector<SeriesPtr> split(const SeriesInfo& s, Criterion c = Criterion::Auto, Criterion* used = nullptr);

// Rótulo do tipo de imagem (ex.: "M\\IN_PHASE" → "em fase"); vazio se não houver nada útil
QString imageTypeLabel(const QString& imageType);

} // namespace seriessplit
