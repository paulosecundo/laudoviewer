#include "Measurement.h"

#include <QColor>
#include <QLocale>
#include <QtMath>
#include <cmath>

QString toolName(Tool t)
{
    switch (t) {
    case Tool::WindowLevel: return QStringLiteral("Janela/Nível");
    case Tool::Pan: return QStringLiteral("Mover");
    case Tool::Zoom: return QStringLiteral("Zoom");
    case Tool::Length: return QStringLiteral("Distância");
    case Tool::Angle: return QStringLiteral("Ângulo");
    case Tool::Cobb: return QStringLiteral("Ângulo de Cobb");
    case Tool::Ellipse: return QStringLiteral("ROI elíptica");
    case Tool::Rectangle: return QStringLiteral("ROI retangular");
    case Tool::Probe: return QStringLiteral("Sonda de pixel");
    case Tool::Arrow: return QStringLiteral("Seta");
    }
    return {};
}

bool isMeasurementTool(Tool t)
{
    return t != Tool::WindowLevel && t != Tool::Pan && t != Tool::Zoom;
}

bool isClickTool(Tool t)
{
    return t == Tool::Angle || t == Tool::Cobb;
}

int requiredPoints(Tool t)
{
    switch (t) {
    case Tool::Probe: return 1;
    case Tool::Angle: return 3;
    case Tool::Cobb: return 4;
    default: return 2;
    }
}

namespace measure {

static QPointF toMm(const QPointF& p, const LoadedImage& img)
{
    return img.hasSpacing ? QPointF(p.x() * img.spacingX, p.y() * img.spacingY) : p;
}

double lengthMm(const QPointF& a, const QPointF& b, const LoadedImage& img)
{
    const QPointF d = toMm(b, img) - toMm(a, img);
    return std::hypot(d.x(), d.y());
}

static double vecAngle(const QPointF& u, const QPointF& v)
{
    const double lu = std::hypot(u.x(), u.y()), lv = std::hypot(v.x(), v.y());
    if (lu <= 0 || lv <= 0)
        return 0;
    double c = (u.x() * v.x() + u.y() * v.y()) / (lu * lv);
    c = std::max(-1.0, std::min(1.0, c));
    return qRadiansToDegrees(std::acos(c));
}

double angleDeg(const QPointF& a, const QPointF& vertex, const QPointF& b, const LoadedImage& img)
{
    return vecAngle(toMm(a, img) - toMm(vertex, img), toMm(b, img) - toMm(vertex, img));
}

double cobbDeg(const QPointF& a1, const QPointF& a2, const QPointF& b1, const QPointF& b2, const LoadedImage& img)
{
    double ang = vecAngle(toMm(a2, img) - toMm(a1, img), toMm(b2, img) - toMm(b1, img));
    return ang > 90 ? 180 - ang : ang;
}

RoiStats roiStats(const Measurement& m, const LoadedImage& img)
{
    RoiStats s;
    if (m.pts.size() < 2)
        return s;
    const QRectF r = QRectF(m.pts[0], m.pts[1]).normalized();
    const double cx = r.center().x(), cy = r.center().y();
    const double ax = r.width() / 2, ay = r.height() / 2;
    const double sx = img.hasSpacing ? img.spacingX : 1, sy = img.hasSpacing ? img.spacingY : 1;
    s.areaMm2 = (m.type == Tool::Ellipse ? M_PI * ax * ay : r.width() * r.height()) * sx * sy;
    if (img.isColor || ax <= 0 || ay <= 0)
        return s;

    const int x0 = std::max(0, int(std::floor(r.left()))), x1 = std::min(img.width - 1, int(std::ceil(r.right())));
    const int y0 = std::max(0, int(std::floor(r.top()))), y1 = std::min(img.height - 1, int(std::ceil(r.bottom())));
    double sum = 0, sum2 = 0;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const double px = x + 0.5, py = y + 0.5; // centro do pixel
            if (m.type == Tool::Ellipse) {
                const double dx = (px - cx) / ax, dy = (py - cy) / ay;
                if (dx * dx + dy * dy > 1.0)
                    continue;
            } else if (!r.contains(px, py)) {
                continue;
            }
            const double v = img.valueAt(x, y);
            if (s.count == 0) {
                s.min = s.max = v;
            } else {
                s.min = std::min(s.min, v);
                s.max = std::max(s.max, v);
            }
            sum += v;
            sum2 += v * v;
            ++s.count;
        }
    }
    if (s.count > 0) {
        s.mean = sum / s.count;
        s.sd = s.count > 1 ? std::sqrt(std::max(0.0, (sum2 - sum * sum / s.count) / (s.count - 1))) : 0;
    }
    return s;
}

static QString num(double v, int prec = 1)
{
    return QLocale(QLocale::Portuguese, QLocale::Brazil).toString(v, 'f', prec);
}

QStringList describe(const Measurement& m, const LoadedImage& img)
{
    const QString unitLen = img.hasSpacing ? QStringLiteral(" mm") : QStringLiteral(" px");
    const QString unitArea = img.hasSpacing ? QStringLiteral(" cm²") : QStringLiteral(" px²");
    const double areaDiv = img.hasSpacing ? 100.0 : 1.0;
    const QString u = img.units.isEmpty() ? QString() : QLatin1Char(' ') + img.units;
    QStringList out;
    switch (m.type) {
    case Tool::Length:
        if (m.pts.size() >= 2)
            out << num(lengthMm(m.pts[0], m.pts[1], img)) + unitLen;
        break;
    case Tool::Angle:
        if (m.pts.size() >= 3)
            out << num(angleDeg(m.pts[0], m.pts[1], m.pts[2], img)) + QStringLiteral("°");
        break;
    case Tool::Cobb:
        if (m.pts.size() >= 4)
            out << QStringLiteral("Cobb: ") + num(cobbDeg(m.pts[0], m.pts[1], m.pts[2], m.pts[3], img)) + QStringLiteral("°");
        break;
    case Tool::Ellipse:
    case Tool::Rectangle: {
        const RoiStats s = roiStats(m, img);
        out << QStringLiteral("Área: ") + num(s.areaMm2 / areaDiv, 2) + unitArea;
        if (s.count > 0) {
            out << QStringLiteral("Média: ") + num(s.mean) + u + QStringLiteral("  DP: ") + num(s.sd);
            out << QStringLiteral("Mín: ") + num(s.min, 0) + QStringLiteral("  Máx: ") + num(s.max, 0);
        }
        if (m.pts.size() >= 2) {
            const QRectF r = QRectF(m.pts[0], m.pts[1]).normalized();
            const double sx = img.hasSpacing ? img.spacingX : 1, sy = img.hasSpacing ? img.spacingY : 1;
            out << num(r.width() * sx) + QStringLiteral(" × ") + num(r.height() * sy) + unitLen;
        }
        break;
    }
    case Tool::Probe:
        if (!m.pts.isEmpty()) {
            const int x = int(std::floor(m.pts[0].x())), y = int(std::floor(m.pts[0].y()));
            if (img.contains(x, y)) {
                if (img.isColor) {
                    const QColor c = img.color.pixelColor(x, y);
                    out << QStringLiteral("RGB %1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue());
                } else {
                    out << num(img.valueAt(x, y), 0) + u;
                }
            }
        }
        break;
    default:
        break;
    }
    return out;
}

} // namespace measure

static QHash<QString, QVector<Measurement>>& storeMap()
{
    static QHash<QString, QVector<Measurement>> store;
    return store;
}

QVector<Measurement>& MeasurementStore::forImage(const QString& key)
{
    return storeMap()[key];
}

void MeasurementStore::clearAll()
{
    storeMap().clear();
}
