#pragma once
#include <QString>
#include <vector>
#include "DicomModel.h"

// Alinhamento anatômico entre o exame atual e o anterior (sem referência espacial comum): para cada série, um perfil
// ao longo dos cortes (fração da imagem ocupada pelo corpo e, na TC, pelo osso). O deslocamento que melhor encaixa os
// dois perfis (correlação cruzada normalizada) diz qual corte do anterior corresponde a qual do atual.
namespace align {

struct Profile {
    std::vector<double> pos;     // posição de cada corte ao longo da normal (mm), crescente
    std::vector<double> body;    // fração do corte ocupada pelo corpo (0-1)
    std::vector<double> bone;    // TC: fração ocupada por osso (0-1); vazio nas outras modalidades
    bool valid() const { return pos.size() >= 5; }
};

struct Shift {
    double mm = 0;       // posição no anterior = posição no atual + mm
    double score = 0;    // correlação (0-1); abaixo de ~0,5 o encaixe é incerto
    bool ok = false;
};

// Perfil da série (lê os cortes pelo cache de imagens; pula de step em step em séries longas)
Profile seriesProfile(const SeriesInfo& series, const Vec3& normal, int maxSlices = 160);
// Perfil a partir de valores já conhecidos (testes)
Shift bestShift(const Profile& current, const Profile& prior, double maxShiftMm = 300, double minOverlapMm = 60);

} // namespace align
