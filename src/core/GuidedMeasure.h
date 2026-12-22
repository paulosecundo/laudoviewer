#pragma once
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>
#include "ImageLoader.h"
#include "Vec3.h"

// Medidas guiadas: o programa pede pontos e linhas, um passo de cada vez, em qualquer corte do exame, e monta o
// resultado numa frase pronta para o laudo.
//  - TA-GT (joelho): linha condilar posterior, garganta troclear e tuberosidade anterior da tíbia;
//  - NASCET / ECST (estenose carotídea): luz residual, ACI distal normal e bulbo;
//  - Cálculo renal: maior diâmetro do cálculo (com a densidade em UH), polos do rim → grupamento calicinal;
//  - Derrame pleural: espessura máxima no plano axial → volume pela fórmula de Hazlinger et al. (2014);
//  - Colapso vertebral: menor altura do corpo e alturas de referência → % de redução e grau de Genant;
//  - Contador de costelas: cada clique marca o arco costal seguinte, à direita ou à esquerda.
namespace guided {

enum class Kind { TaGt, Carotid, RenalStone, PleuralEffusion, Ribs, VertebralHeight };
enum class StepType { Point, Line };

struct Step {
    StepType type = StepType::Point;
    QString tag;        // rótulo curto desenhado na imagem ("GT", "TA", "Luz")
    QString prompt;     // instrução ("Clique no ponto mais profundo da garganta troclear")
    bool optional = false;
};

// Ponto marcado numa imagem: coordenadas do paciente (mm) e da imagem (pixels) e o plano da imagem
struct Point {
    Vec3 world;
    Vec3 normal;        // normal do plano da imagem
    QString imageKey;
    QPointF pixel;
};

struct Mark {
    bool done = false, skipped = false;
    Point a, b;                     // b só nas linhas
    QString label;                  // costelas: "D5", "E1"
    bool hasDensity = false;        // cálculo renal: densidade dentro do círculo do diâmetro
    double huMean = 0, huMax = 0;
    double lengthMm() const { return (b.world - a.world).length(); }
};

enum class Side { Auto, Right, Left };

struct Options {
    Side side = Side::Auto;
    bool sideGuessRight = false;    // lado deduzido quando Auto (cálculo renal: posição no corte)
    bool hasSideGuess = false;
    // Costelas
    int ribStart = 1;               // número do primeiro arco marcado
    int ribDirection = 1;           // +1 descendo, −1 subindo
    QString level;                  // colapso vertebral: "L1" (vazio = não informado)
};

QString title(Kind k);
QString shortName(Kind k);                       // id para objectName/menus ("tagt")
bool usesSide(Kind k);
bool isCounter(Kind k);                          // passos sem fim (costelas)
QVector<Step> steps(Kind k);                     // nos contadores: o passo que se repete
// Passo atual (índice do primeiro não feito/pulado) e se acabou
int currentStep(Kind k, const QVector<Mark>& marks);
bool complete(Kind k, const QVector<Mark>& marks);

// Densidade (média e máxima) dentro do círculo cujo diâmetro é o segmento a–b (pixels da imagem)
bool circleDensity(const LoadedImage& img, const QPointF& a, const QPointF& b, double* mean, double* max);

// Volume do derrame pleural (mL) pela espessura máxima b (cm) no plano axial: 0,365b³ − 4,529b² + 159,723b − 88,377
double hazlingerVolume(double depthCm);
// NASCET e ECST (%), 0 a 100
// Redução da altura do corpo vertebral (%), 0 a 100, e grau de Genant (0 a 3) pelo percentual arredondado:
// < 20% sem redução significativa; 20–25% grau 1; 26–40% grau 2; > 40% grau 3
double heightLoss(double heightMm, double referenceMm);
int genantGrade(double lossPercent);
double nascet(double residualMm, double distalMm);
double ecst(double residualMm, double bulbMm);
// Grupamento calicinal pela altura do cálculo entre os polos: 0 inferior, 1 médio, 2 superior
int calyxGroup(double zStone, double zUpper, double zLower);
// TA-GT: distância (mm) entre a garganta troclear e a tuberosidade medida ao longo da linha condilar posterior
double taGtDistance(const Point& condyleA, const Point& condyleB, const Point& groove, const Point& tubercle);
// Rótulo da costela: "D5" / "E12"
QString ribLabel(bool right, int number);

struct Result {
    QString text;          // frase para o laudo (vazia enquanto faltar passo obrigatório)
    QStringList details;   // valores parciais e referências
    double percent = -1;   // colapso vertebral: % de redução (−1 = ainda sem valor)
};
Result compute(Kind k, const QVector<Mark>& marks, const Options& opt);

} // namespace guided
