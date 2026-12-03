#pragma once
#include <QHash>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>
#include "core/ImageLoader.h"

enum class Tool { WindowLevel, Pan, Zoom, Length, Angle, Cobb, Ellipse, Rectangle, Probe, Arrow };

QString toolName(Tool t);
bool isMeasurementTool(Tool t);
bool isClickTool(Tool t);      // criada por cliques sucessivos (ângulo, Cobb)
int requiredPoints(Tool t);

// Medida/anotação em coordenadas de pixel da imagem.
struct Measurement {
    Tool type = Tool::Length;
    QVector<QPointF> pts;
};

namespace measure {
// Linhas de texto do rótulo (comprimento, ângulo, estatísticas da ROI...).
QStringList describe(const Measurement& m, const LoadedImage& img);
double lengthMm(const QPointF& a, const QPointF& b, const LoadedImage& img);
double angleDeg(const QPointF& a, const QPointF& vertex, const QPointF& b, const LoadedImage& img);
double cobbDeg(const QPointF& a1, const QPointF& a2, const QPointF& b1, const QPointF& b2, const LoadedImage& img);

struct RoiStats {
    int count = 0;
    double mean = 0, sd = 0, min = 0, max = 0, areaMm2 = 0;
};
RoiStats roiStats(const Measurement& m, const LoadedImage& img);
}

// Medidas por imagem (chave = arquivo#quadro), compartilhadas entre viewports.
class MeasurementStore {
public:
    static QVector<Measurement>& forImage(const QString& key);
    static void clearAll();
};
