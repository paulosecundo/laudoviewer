#pragma once
#include <QJsonArray>
#include <QLineF>
#include <QHash>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>
#include "core/ImageLoader.h"

enum class Tool { WindowLevel, Pan, Zoom, Length, Angle, Cobb, Ellipse, Rectangle, Probe, Arrow, Magnifier, Bidimensional, Crosshair, Scroll, Polygon, Polyline, Vertebra, Text, Freehand };

QString toolName(Tool t);
bool isMeasurementTool(Tool t);
bool isClickTool(Tool t);      // criada por cliques sucessivos (ângulo, Cobb, polígonos)
bool isPolyTool(Tool t);       // polígono fechado ou aberto: número livre de pontos
int requiredPoints(Tool t);

// Medida/anotação em coordenadas de pixel da imagem.
struct Measurement {
    Measurement() = default;
    Measurement(Tool t, QVector<QPointF> p) : type(t), pts(std::move(p)) {}

    Tool type = Tool::Length;
    QVector<QPointF> pts;
    // Preenchidos ao gravar (lista de medidas / laudo)
    quint64 seq = 0;              // ordem de criação
    QString imageKey;             // arquivo#quadro
    QString context;              // ex.: "S2 Im 12"
    QStringList summary;          // texto da medida
    std::vector<double> diametersMm; // distância (1) ou eixos da bidimensional (2)
    QStringList extra;            // linhas a mais no rótulo (ex.: volume da medição automática de lesão)
    QVector<QLineF> outline;      // contorno desenhado junto (pixels da imagem)
    QString text;                 // anotação de texto (ferramenta Texto)
    QString name;                 // nome da lesão (ex.: "Lesão 1"), o mesmo entre exames
    QString priorText;            // valor no exame anterior (ex.: "anterior 12,0 mm em 01/06/2026; +25,0%")
    // Distância em 3D (pontos em cortes diferentes): pontos no paciente (mm). pts são as projeções no corte da medida,
    // que é o do 2º ponto; os outros cortes da série (seriesUid) entre os dois pontos também mostram a linha
    bool spatial = false;
    Vec3 w0, w1;
    QString seriesUid;
    QPointF labelOffset;          // rótulo arrastado pelo usuário (pixels da imagem a partir da posição padrão)
};

namespace measure {
// Linhas de texto do rótulo (comprimento, ângulo, estatísticas da ROI...).
QStringList describe(const Measurement& m, const LoadedImage& img);
double lengthMm(const QPointF& a, const QPointF& b, const LoadedImage& img);
// Pixel ↔ posição no paciente (mm, LPS); só com orientação, posição e espaçamento
bool hasGeometry(const LoadedImage& img);
Vec3 toWorld(const QPointF& p, const LoadedImage& img);
QPointF fromWorld(const Vec3& w, const LoadedImage& img, double* depth = nullptr);   // depth: distância ao plano (mm)
// Polígono: área (mm²) pela fórmula do cadarço e perímetro/comprimento (mm; fechado inclui o último lado)
double polygonAreaMm2(const QVector<QPointF>& pts, const LoadedImage& img);
// Curva suave (Hermite, tangentes curtas) passando pelos pontos clicados: os lados do polígono e da polilinha fazem uma leve curva.
// Devolve a linha densa (samples pontos por lado); com menos de 3 pontos devolve os próprios pontos.
QVector<QPointF> smoothPath(const QVector<QPointF>& pts, bool closed, int samples = 12);
double pathLengthMm(const QVector<QPointF>& pts, bool closed, const LoadedImage& img);
double angleDeg(const QPointF& a, const QPointF& vertex, const QPointF& b, const LoadedImage& img);
double cobbDeg(const QPointF& a1, const QPointF& a2, const QPointF& b1, const QPointF& b2, const LoadedImage& img);

struct RoiStats {
    int count = 0;
    double mean = 0, sd = 0, min = 0, max = 0, areaMm2 = 0, median = 0;
};
bool isRoi(Tool t);   // elipse, retângulo ou polígono fechado
// values: se não for nulo, recebe os valores dos pixels dentro da ROI (histograma)
RoiStats roiStats(const Measurement& m, const LoadedImage& img, QVector<double>* values = nullptr);

// Ponto final do eixo curto, perpendicular (em mm) ao eixo longo a-b, partindo de start.
QPointF perpendicularEnd(const QPointF& a, const QPointF& b, const QPointF& start, const QPointF& p,
                         const LoadedImage& img);
std::vector<double> diameters(const Measurement& m, const LoadedImage& img);
// Ajuste de uma medida pronta: move o ponto 'index' para p. Na bidimensional, mover uma ponta do eixo longo
// mantém o eixo curto perpendicular (mesma posição relativa e comprimentos); mover o curto o mantém perpendicular.
void movePoint(Measurement& m, int index, const QPointF& p, const LoadedImage& img);
// Alças para ajustar uma medida pronta (coordenadas da imagem). Elipse/retângulo: bordas esquerda, direita,
// de cima e de baixo e o centro (mover); distância: as duas pontas e o meio (mover). Nas outras, os próprios pontos.
QVector<QPointF> handles(const Measurement& m);
// Arrasta a alça 'index' até p. circle: elipse vira círculo (mesmo raio em mm nos dois eixos), retângulo vira quadrado.
void moveHandle(Measurement& m, int index, const QPointF& p, const LoadedImage& img, bool circle = false);
// Canto oposto do desenho da elipse/retângulo a partir de 'start', forçando círculo/quadrado (mesma medida em mm)
QPointF squareCorner(const QPointF& start, const QPointF& p, const LoadedImage& img);
// Refaz o texto e os diâmetros depois de um ajuste
void refresh(Measurement& m, const LoadedImage& img);
// Volume do elipsoide (π/6 · a · b · c), diâmetros em mm, resultado em mL (cm³).
double ellipsoidVolumeMl(double a, double b, double c);
}

namespace measure {
// Leva uma medida de uma imagem para outra (copiar e colar). Mesmo referencial e planos paralelos: a medida vai
// para a mesma posição do paciente (ex.: outra fase do dinâmico, outro corte da série). Senão: mesmo tamanho em mm,
// na mesma posição relativa da imagem. sameImage: colar na própria imagem desloca um pouco para não sobrepor.
Measurement transferTo(const Measurement& m, const LoadedImage& from, const LoadedImage& to, bool sameFrame,
                       bool sameImage);
}

namespace measure {
// Gravação das medidas (recuperação após travamento)
QJsonArray toJson(const QVector<Measurement>& list);
QVector<Measurement> fromJson(const QJsonArray& arr);
}

// Medidas por imagem (chave = arquivo#quadro), compartilhadas entre viewports.
class MeasurementStore {
public:
    static QVector<Measurement>& forImage(const QString& key);
    static void add(const QString& key, Measurement m);
    static void removeAt(const QString& key, int index);
    static void clearImage(const QString& key);
    static void clearAll();
    static QVector<Measurement> all(); // todas, em ordem de criação
    static QVector<Measurement> spatialOf(const QString& seriesUid);   // distâncias 3D desta série
    static bool removeBySeq(quint64 seq);
    static Measurement* bySeq(quint64 seq);   // nullptr se não existir
    // Medida selecionada (clicada ou recém-criada): Ctrl+C copia, a curva de realce usa. 0 = nenhuma
    static quint64 selected();
    static void setSelected(quint64 seq);
    // Área de transferência de medidas (Ctrl+C / Ctrl+V), com a imagem de origem para transpor a posição
    struct Clip {
        Measurement m;
        ImagePtr source;
        QString frameOfReference;
        QString sourceKey;
    };
    static void setClipboard(const Clip& c);
    static const Clip* clipboard();   // nullptr se vazia
};

// Avisa a interface quando medidas são criadas ou apagadas.
class MeasurementNotifier : public QObject {
    Q_OBJECT
public:
    static MeasurementNotifier& instance();
signals:
    void changed();
};
