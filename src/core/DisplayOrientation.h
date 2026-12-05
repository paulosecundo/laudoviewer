#pragma once
#include "Vec3.h"

// Orientação padrão de exibição dos cortes: para imagens gravadas em outra orientação (ex.: RM de mamas adquirida
// com o eixo de fase trocado), calcula o giro e o espelhamento que deixam o corte como o radiologista espera ver.
//   axial:    anterior para cima, direita do paciente à esquerda do quadro
//   coronal:  cabeça para cima, direita do paciente à esquerda do quadro
//   sagital:  cabeça para cima, anterior à esquerda do quadro
namespace orient {

// Mesma convenção do quadro: tela = espelho(flipH, flipV) · giro(rotation, sentido horário) · imagem
struct Transform {
    int rotation = 0;     // 0, 90, 180 ou 270
    bool flipH = false;
    bool flipV = false;
    bool isIdentity() const { return rotation == 0 && !flipH && !flipV; }
};

// Direção no paciente (LPS) de um passo na tela (dx, dy), dada a orientação da imagem (linha e coluna)
Vec3 screenToPatient(const Vec3& row, const Vec3& col, const Transform& t, double dx, double dy);

// Giro/espelhamento que leva a imagem à orientação padrão (identidade se já estiver nela ou se a orientação for
// inválida). Planos oblíquos vão para o plano principal mais próximo.
Transform standardDisplay(const Vec3& row, const Vec3& col);

} // namespace orient
