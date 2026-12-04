#pragma once
#include <QPointF>
#include <QString>
#include <atomic>
#include <utility>
#include <memory>
#include <vector>
#include "Mpr.h"

// Volumetria hepática na TC (fase portal): crescimento de região 3D a partir de uma semente, com separação de órgãos
// vizinhos por abertura morfológica, preenchimento dos vasos internos, correção com pincel e divisão por um plano de
// ressecção (fígado remanescente futuro). A máscara fica na grade dos cortes originais da série.
namespace liver {

struct Params {
    Vec3 seed;                 // ponto no fígado (coordenadas do paciente, mm)
    double lo = 60, hi = 200;  // faixa de densidade (HU)
    double separationMm = 5;   // raio da abertura: pontes mais finas que ~2× isso são cortadas (0 = sem separação)
    bool fillVessels = true;   // preenche, corte a corte, os buracos internos (vasos, pequenas lesões)
    int firstSlice = -1;       // limites (índices dos cortes do volume, inclusive); -1 = todos
    int lastSlice = -1;
};

struct Segmentation {
    VolumePtr vol;
    std::vector<std::vector<uint8_t>> mask;   // [corte][y * nx + x], 1 = fígado
    Params params;
    int version = 0;                          // muda a cada edição (para o desenho saber quando atualizar)

    double sliceThickness(int k) const;       // mm ao longo da normal (metade da distância aos vizinhos)
    double volumeMl() const;
    double meanValue() const;                 // densidade média (HU)
    int firstSlice() const;                   // primeiro e último corte com fígado (-1 se vazio)
    int lastSlice() const;
    double heightMm() const;                  // extensão craniocaudal
    // Corte do volume que corresponde a uma imagem (pela posição), -1 se não houver
    int sliceFor(const LoadedImage& img) const;
    Vec3 world(int k, double x, double y) const;   // centro do pixel (x, y) do corte k
};
using SegPtr = std::shared_ptr<Segmentation>;

// Faixa de densidade sugerida pela vizinhança da semente (média ± max(45, 2,5 DP), limitada a ±100)
bool suggestRange(const Volume& vol, const Vec3& seed, double* lo, double* hi, double* mean = nullptr);

SegPtr segment(const VolumePtr& vol, const Params& p, QString* error = nullptr, std::atomic<int>* progress = nullptr);

// Pincel circular no corte k (raio em mm): add = incluir, senão apagar. Devolve o número de pixels alterados.
int paint(Segmentation& seg, int k, const QPointF& centerPx, double radiusMm, bool add);
// Cortes alcançados a partir de k: até aboveMm na direção da cabeça e belowMm na dos pés (distância entre centros
// dos cortes ao longo da normal). Devolve [primeiro, último] em índices do volume.
std::pair<int, int> sliceRange(const Segmentation& seg, int k, double aboveMm, double belowMm);
// Pincel aplicado ao corte k e aos cortes acima/abaixo dentro do alcance (mesma posição e raio). Pixels alterados.
int paintRange(Segmentation& seg, int k, const QPointF& centerPx, double radiusMm, bool add, double aboveMm,
               double belowMm);

// Cortes-chave para ajuste rápido: cortes regularmente espaçados (spacingMm, ex. 10 mm) ao longo do fígado.
// Corrige-se só neles; os intermediários são interpolados pela forma e o volume sai também por Cavalieri.
std::vector<int> keySlices(const Segmentation& seg, double spacingMm);
// Refaz os cortes entre chaves consecutivas (de keys[i] a keys[i+1]) por interpolação da distância com sinal.
// Só os pares que tocam o intervalo [fromKey, toKey] de índices em keys (padrão: todos).
void interpolateBetweenKeys(Segmentation& seg, const std::vector<int>& keys, int fromKey = 0, int toKey = -1);
// Volume pelo princípio de Cavalieri: soma das áreas nos cortes-chave × espaçamento (mL)
double cavalieriMl(const Segmentation& seg, const std::vector<int>& keys, double spacingMm);
double areaMm2(const Segmentation& seg, int k);

// Divide a máscara por um plano (ponto e normal): A = lado para onde a normal aponta
struct Split {
    double volumeA = 0, volumeB = 0;
};
Split splitByPlane(const Segmentation& seg, const Vec3& point, const Vec3& normal);

// Rótulos da máscara para cada pixel de uma imagem com geometria (corte original ou reconstrução):
// 0 = fora, 1 = fígado (lado A do plano, se houver), 2 = lado B. Vazio se a imagem não tiver geometria.
struct Plane {
    bool valid = false;
    Vec3 point, normal;
};
std::vector<uint8_t> labelsForImage(const Segmentation& seg, const LoadedImage& img, const Plane& plane = {});

// Nome do lado para onde a normal aponta (coordenadas do paciente LPS): "esquerdo", "direito", "posterior"...
QString sideName(const Vec3& normal);

// Superfície corporal (Mosteller, m²) e volume hepático padrão (Vauthey 2002, mL)
double bodySurfaceArea(double weightKg, double heightCm);
double standardLiverVolume(double bsa);

// Peso (kg) e altura (cm) do cabeçalho DICOM (PatientWeight, PatientSize), 0 se ausentes
void readBody(const QString& dicomPath, double* weightKg, double* heightCm);

} // namespace liver
