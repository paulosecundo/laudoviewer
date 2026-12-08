#pragma once
#include <QString>
#include <atomic>
#include <functional>
#include "Vec3.h"

struct Volume;

// Alinhamento automático da TC de crânio.
//  1) Plano médio sagital: busca (grosseira e depois fina) do plano de maior simetria direita–esquerda do crânio e do
//     encéfalo, variando a rotação no plano axial (yaw), a inclinação lateral (roll) e o deslocamento;
//  2) Inclinação anteroposterior: eixo maior do conteúdo intracraniano no plano médio sagital, que acompanha de perto a
//     linha comissural (CA-CP).
// O resultado são os eixos do crânio (esquerda, posterior, superior) para montar axial, coronal e sagital alinhados.
namespace headalign {

struct Result {
    bool ok = false;
    QString error;
    Vec3 center;                 // ponto do plano médio sagital no centro do crânio (mm, LPS)
    Vec3 left, posterior, superior;   // eixos ortonormais do crânio (esquerda × posterior = superior)
    double yawDeg = 0, rollDeg = 0, pitchDeg = 0;   // correções encontradas
    double symmetry = 0;         // 0 a 1: quanto o plano encontrado é simétrico (1 = perfeito)
};

using Sampler = std::function<float(const Vec3&, bool* inside)>;

// bboxMin/bboxMax: caixa (LPS) que contém o volume
Result align(const Sampler& sample, const Vec3& bboxMin, const Vec3& bboxMax, std::atomic<int>* progress = nullptr);
Result align(const Volume& vol, std::atomic<int>* progress = nullptr);

} // namespace headalign
