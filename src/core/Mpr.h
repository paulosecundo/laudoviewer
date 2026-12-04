#pragma once
#include <QString>
#include <atomic>
#include <memory>
#include <vector>
#include "DicomModel.h"
#include "ImageLoader.h"

// Volume formado pelos cortes de uma série (sem copiar os pixels: guarda as imagens decodificadas).
// A amostragem trabalha em coordenadas do paciente (mm, LPS), então funciona com espaçamento irregular entre
// cortes e com inclinação do gantry (cada corte usa a própria origem).
struct Volume {
    int nx = 0, ny = 0;
    double sx = 1, sy = 1;               // mm por pixel (coluna, linha)
    Vec3 row, col, normal;               // eixos da aquisição
    std::vector<ImagePtr> slices;        // ordenados pela posição ao longo da normal
    std::vector<Vec3> origins;           // ImagePositionPatient de cada corte
    std::vector<double> z;               // posição de cada corte ao longo da normal (crescente)
    double sliceGap = 1;                 // mediana da distância entre cortes
    bool tilted = false;                 // gantry inclinado (origens deslocadas no plano)
    float background = 0;                // valor fora do volume (mínimo da série)
    SeriesPtr source;

    // Valor interpolado (trilinear) no ponto p. inside = false se p estiver fora do volume.
    float sample(const Vec3& p, bool* inside) const;
    void corners(Vec3 out[8]) const;
};
using VolumePtr = std::shared_ptr<const Volume>;

namespace mpr {

// Valores a partir de kCustomPlaneBase identificam planos oblíquos registrados com registerPlane().
enum class Plane { Axial = 0, Coronal = 1, Sagittal = 2, Original = 3 };
constexpr int kCustomPlaneBase = 1000;
enum class Mode { Average = 0, Mip = 1, MinIp = 2 };

QString planeName(Plane p);
QString modeName(Mode m);

// Monta o volume a partir de uma série de cortes paralelos (TC/RM). Carrega os cortes pelo ImageCache.
VolumePtr buildVolume(const SeriesPtr& series, QString* error = nullptr, std::atomic<int>* progress = nullptr);

// Plano oblíquo: u = direita da imagem, v = baixo (ortonormais em coordenadas do paciente).
// reverse = true faz os cortes avançarem no sentido de -(u × v) (como no axial, da cabeça para os pés).
// Planos iguais (até 0,1°) reaproveitam o mesmo identificador.
Plane registerPlane(const Vec3& u, const Vec3& v, bool reverse = false);
// Eixos de qualquer plano (padrão ou oblíquo). step = direção de avanço dos cortes (opcional).
bool planeAxes(Plane plane, Vec3* u, Vec3* v, Vec3* step = nullptr);
bool isOblique(Plane plane);
// Gira o vetor p em torno do eixo (unitário) pelo ângulo em radianos (regra da mão direita)
Vec3 rotate(const Vec3& p, const Vec3& axis, double angle);

int registerVolume(const VolumePtr& volume);    // devolve um identificador
VolumePtr volume(int id);
void releaseVolume(int id);

// Série virtual: cada imagem é calculada sob demanda (ImageCache reconhece o caminho "mpr:").
// thicknessMm = 0: corte fino. Mode vale para a espessura (média, projeção de máxima ou de mínima intensidade).
SeriesPtr makeSeries(int volumeId, Plane plane, Mode mode, double thicknessMm);

struct Spec {
    int volumeId = -1;
    Plane plane = Plane::Axial;
    Mode mode = Mode::Average;
    double thickness = 0;
};
bool parseSeries(const SeriesPtr& series, Spec* spec);   // false se não for série de reconstrução
bool isVirtualPath(const QString& path);
std::shared_ptr<FrameList> render(const QString& path, QString* error = nullptr);
// Cortes finos guardados para as projeções espessas (rolar MIP/MinIP/média só calcula o corte que entra)
void clearSliceCache();
size_t sliceCacheCount();

} // namespace mpr
