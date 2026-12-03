#pragma once
#include <vector>
#include "DicomModel.h"
#include "DicomUtils.h"

// Metadados de RM usados pela difusão (valor de b) e pelo dinâmico (tempo e fase).
namespace mrmeta {

// Valor de b em s/mm², ou -1. Tag padrão (0018,9087), também dentro da MR Diffusion Sequence, e as privadas
// de Siemens (0019,100C), GE (0043,1039) e Philips (2001,1003).
double bValue(DcmItem* dataset);
// Horário de aquisição em segundos desde a meia-noite (AcquisitionTime, senão ContentTime), ou -1
double acquisitionSeconds(DcmItem* dataset);
// Temporal Position Identifier (0020,0100), ou 0
int temporalPosition(DcmItem* dataset);
// "HHMMSS.fff" → segundos, ou -1
double timeToSeconds(const QString& hhmmss);

// Mesma pilha de cortes (mesma orientação e as mesmas posições, tolerância de 0,5 mm). map[i] = índice em
// "other" da imagem na posição da imagem i de "ref".
bool sameStack(const SeriesInfo& ref, const SeriesInfo& other, std::vector<int>* map = nullptr);
// Valor de b comum a todas as imagens da série, ou -1
double uniformBValue(const SeriesInfo& series);
// Horário médio de aquisição da série (segundos), ou -1
double meanAcquisitionTime(const SeriesInfo& series);

} // namespace mrmeta
