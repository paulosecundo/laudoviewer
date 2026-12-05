#pragma once
#include <QString>
#include <memory>
#include <vector>
#include "DicomModel.h"
#include "ImageLoader.h"
#include "Vec3.h"

// MPR curvo (reconstrução curva "esticada"): um trajeto desenhado num plano (vaso, ureter, coluna, colédoco) vira
// uma imagem em que o trajeto fica reto, de cima para baixo, e a largura mostra o volume dos dois lados dele.
// Cada imagem da série gira o plano de corte em torno do trajeto (passos iguais até 180°): rolar as imagens dá
// a volta no vaso. Distâncias ao longo do trajeto e através dele são medidas reais (mm).
namespace cpr {

struct Curve {
    int volumeId = -1;
    std::vector<Vec3> points;    // trajeto reamostrado em passos iguais (mm, coordenadas do paciente)
    std::vector<Vec3> tangents;
    Vec3 viewNormal;             // normal do plano em que foi desenhado (ângulo 0 corta neste plano... ver .cpp)
    double step = 0.5;           // mm entre amostras
    double halfWidthMm = 40;     // largura de cada lado do trajeto
    int angles = 18;             // imagens na série (180° / angles por imagem)
    double lengthMm = 0;
};

// Registra o trajeto (pontos de controle em mm, já na ordem do desenho). Devolve -1 se o trajeto for curto demais
// (menos de 2 pontos ou menos de 5 mm). step <= 0: usa o menor espaçamento do volume.
int registerCurve(int volumeId, const std::vector<Vec3>& controlPoints, const Vec3& viewNormal, double halfWidthMm = 40,
                  int angles = 18, double step = 0);
std::shared_ptr<const Curve> curve(int id);
void releaseCurvesOf(int volumeId);

// Série virtual (caminhos "cpr:<id>:<k>"); a imagem k gira k·180°/angles em torno do trajeto
SeriesPtr makeSeries(int curveId);
bool isVirtualPath(const QString& path);
std::shared_ptr<FrameList> render(const QString& path, QString* error = nullptr);
// Ângulo da imagem k em graus
double angleOf(const Curve& c, int k);

} // namespace cpr
