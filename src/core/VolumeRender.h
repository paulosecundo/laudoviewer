#pragma once
#include <QImage>
#include <QString>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>
#include "Mpr.h"

// Renderização de volume 3D por ray casting (projeção ortográfica), sem VTK.
// O volume do MPR é reamostrado uma vez numa grade regular alinhada aos eixos do paciente (LPS), com voxels
// cúbicos, e cada pixel da tela lança um raio que acumula cor e opacidade pela função de transferência.
struct VolumeGrid {
    int nx = 0, ny = 0, nz = 0;
    double spacing = 1;          // mm (voxel cúbico)
    Vec3 origin;                 // centro do voxel (0,0,0), em coordenadas do paciente
    float vmin = 0, vmax = 1;    // faixa dos valores (os dados são quantizados em 16 bits nessa faixa)
    float low = 0, high = 1;     // percentis 1 e 99,5 (presets relativos, para RM)
    QString modality;
    std::vector<uint16_t> data;  // índice = (z * ny + y) * nx + x

    Vec3 center() const;
    Vec3 boxMin() const { return origin; }
    Vec3 boxMax() const;
    float toValue(float q) const { return vmin + q * (vmax - vmin) / 65535.0f; }
    float toQ(float v) const;
    // Valor quantizado com interpolação trilinear (coordenadas em voxels)
    float sampleQ(double gx, double gy, double gz) const;
    float valueAt(const Vec3& p) const;   // em unidades da modalidade (HU na TC)
};
using GridPtr = std::shared_ptr<const VolumeGrid>;

namespace vr {

// maxDim limita a maior dimensão da grade (memória e velocidade). Voxels fora da aquisição recebem o fundo.
GridPtr buildGrid(const Volume& volume, int maxDim = 384, std::atomic<int>* progress = nullptr);

struct TfPoint {
    double value;      // HU (ou fração entre os percentis 1 e 99,5, se o preset for relativo)
    QRgb color;
    double opacity;    // por milímetro de tecido atravessado (0 a 1)
};

struct Preset {
    QString name;
    bool relative = false;   // pontos em fração da faixa do exame (RM, PET); senão, em HU
    bool mip = false;        // projeção de máxima intensidade (sem cor)
    bool shade = true;       // iluminação pela normal (superfícies)
    std::vector<TfPoint> points;
};
const std::vector<Preset>& presets();
int defaultPreset(const QString& modality);   // índice em presets()

enum class View { Anterior, Posterior, Right, Left, Superior, Inferior };
QString viewName(View v);

// Câmera ortográfica: right/up = eixos da tela (paciente), mmPerPixel = zoom, center = ponto no centro da tela
struct Camera {
    Vec3 right{1, 0, 0}, up{0, 0, 1};
    Vec3 center;
    double mmPerPixel = 1;
    Vec3 dir() const { return up.cross(right).normalized(); }   // para dentro da tela
    // Gira pela tela: dx em torno do eixo vertical, dy em torno do horizontal (radianos)
    void rotate(double dxRad, double dyRad);
    void roll(double rad);
};
Camera standardView(View v, const VolumeGrid& grid, int width, int height);

// shift desloca a função de transferência (HU, ou fração nos presets relativos): ajusta o limiar
// downscale > 1 renderiza em resolução menor (interação) e amplia
QImage render(const VolumeGrid& grid, const Camera& cam, const Preset& preset, int width, int height,
              double shift = 0, int downscale = 1);

} // namespace vr
