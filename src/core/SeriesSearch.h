#pragma once
#include <QString>
#include "DicomModel.h"

// Pesquisa na lista de estudos e séries: todas as palavras digitadas precisam aparecer, em qualquer ordem, sem
// diferença de acentos nem maiúsculas. Procura na descrição, modalidade, região e plano da série (axial, coronal ou
// sagital, mesmo que a descrição não diga), na descrição e data do exame e no nome do paciente. Uma palavra só com
// algarismos vale para o número da série ou para um número da descrição ("5" acha "5 mm", não "15 mm").
namespace seriessearch {

QString normalized(const QString& text);   // minúsculas, sem acentos
bool matches(const StudyInfo& study, const SeriesInfo& series, const QString& query, bool hidePatient = false);

} // namespace seriessearch
