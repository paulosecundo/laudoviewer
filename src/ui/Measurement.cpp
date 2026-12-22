#include <optional>
#include <functional>
#include "Measurement.h"
#include <QJsonObject>

#include <QColor>
#include <QLocale>
#include <QPolygonF>
#include <QtMath>
#include <algorithm>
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
    case Tool::Magnifier: return QStringLiteral("Lupa");
    case Tool::Bidimensional: return QStringLiteral("Bidimensional");
    case Tool::Crosshair: return QStringLiteral("Cruz (MPR)");
    case Tool::Scroll: return QStringLiteral("Rolar imagens");
    case Tool::Polygon: return QStringLiteral("Polígono fechado");
    case Tool::Polyline: return QStringLiteral("Polígono aberto");
    case Tool::Vertebra: return QStringLiteral("Contador de vértebras");
    case Tool::Text: return QStringLiteral("Texto");
    case Tool::Freehand: return QStringLiteral("ROI à mão livre");
    }
    return {};
}

bool isMeasurementTool(Tool t)
{
    return t != Tool::WindowLevel && t != Tool::Pan && t != Tool::Zoom && t != Tool::Magnifier && t != Tool::Crosshair &&
           t != Tool::Vertebra;
}

bool isClickTool(Tool t)
{
    return t == Tool::Angle || t == Tool::Cobb || isPolyTool(t);
}

bool isPolyTool(Tool t)
{
    return t == Tool::Polygon || t == Tool::Polyline;
}

int requiredPoints(Tool t)
{
    switch (t) {
    case Tool::Probe: return 1;
    case Tool::Text: return 1;     // só o texto (1 ponto) ou seta com texto (2 pontos)
    case Tool::Bidimensional: return 4;
    case Tool::Angle: return 3;
    case Tool::Cobb: return 4;
    case Tool::Polygon: return 3;
    case Tool::Freehand: return 3;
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

bool hasGeometry(const LoadedImage& img)
{
    return img.hasOrientation && img.hasPosition && img.hasSpacing;
}

Vec3 toWorld(const QPointF& p, const LoadedImage& img)
{
    return img.position + img.rowDir * (p.x() * img.spacingX) + img.colDir * (p.y() * img.spacingY);
}

QPointF fromWorld(const Vec3& w, const LoadedImage& img, double* depth)
{
    const Vec3 d = w - img.position;
    if (depth)
        *depth = d.dot(img.rowDir.cross(img.colDir).normalized());
    return QPointF(d.dot(img.rowDir) / img.spacingX, d.dot(img.colDir) / img.spacingY);
}

double polygonAreaMm2(const QVector<QPointF>& pts, const LoadedImage& img)
{
    double a = 0;
    for (int i = 0; i < pts.size(); ++i) {
        const QPointF p = toMm(pts[i], img), q = toMm(pts[(i + 1) % pts.size()], img);
        a += p.x() * q.y() - q.x() * p.y();
    }
    return std::abs(a) / 2;
}

QVector<QPointF> smoothPath(const QVector<QPointF>& pts, bool closed, int samples)
{
    constexpr double kCurve = 0.15;
    const int n = pts.size();
    if (n < 3)
        return pts;
    auto at = [&](int i) {
        if (closed)
            return pts[((i % n) + n) % n];
        return pts[std::clamp(i, 0, n - 1)];
    };
    QVector<QPointF> out;
    const int segs = closed ? n : n - 1;
    out.reserve(segs * samples + 1);
    for (int i = 0; i < segs; ++i) {
        const QPointF p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
        // Hermite com tangentes curtas (0,15 × vizinhos): curva leve, sem "inchar" o contorno como a Catmull-Rom
        const QPointF m1 = (p2 - p0) * kCurve, m2 = (p3 - p1) * kCurve;
        for (int k = 0; k < samples; ++k) {
            const double t = double(k) / samples, t2 = t * t, t3 = t2 * t;
            out << p1 * (2 * t3 - 3 * t2 + 1) + m1 * (t3 - 2 * t2 + t) + p2 * (-2 * t3 + 3 * t2) + m2 * (t3 - t2);
        }
    }
    if (!closed)
        out << pts.last();
    return out;
}

double pathLengthMm(const QVector<QPointF>& pts, bool closed, const LoadedImage& img)
{
    double len = 0;
    for (int i = 1; i < pts.size(); ++i)
        len += lengthMm(pts[i - 1], pts[i], img);
    if (closed && pts.size() > 2)
        len += lengthMm(pts.last(), pts.first(), img);
    return len;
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

bool isRoi(Tool t)
{
    return t == Tool::Ellipse || t == Tool::Rectangle || t == Tool::Polygon || t == Tool::Freehand;
}

RoiStats roiStats(const Measurement& m, const LoadedImage& img, QVector<double>* values)
{
    RoiStats s;
    QVector<double> all;
    if (m.pts.size() < 2)
        return s;
    const bool isPoly = m.type == Tool::Polygon || m.type == Tool::Freehand;
    // mão livre: o próprio traçado (pontos densos); polígono: a curva suave pelos vértices
    const QPolygonF poly(m.type == Tool::Polygon ? smoothPath(m.pts, true) : m.pts);
    const QRectF r = isPoly ? poly.boundingRect() : QRectF(m.pts[0], m.pts[1]).normalized();
    const double cx = r.center().x(), cy = r.center().y();
    const double ax = r.width() / 2, ay = r.height() / 2;
    const double sx = img.hasSpacing ? img.spacingX : 1, sy = img.hasSpacing ? img.spacingY : 1;
    s.areaMm2 = isPoly ? polygonAreaMm2(poly, img)
                       : (m.type == Tool::Ellipse ? M_PI * ax * ay : r.width() * r.height()) * sx * sy;
    if (img.isColor || ax <= 0 || ay <= 0)
        return s;

    const int x0 = std::max(0, int(std::floor(r.left()))), x1 = std::min(img.width - 1, int(std::ceil(r.right())));
    const int y0 = std::max(0, int(std::floor(r.top()))), y1 = std::min(img.height - 1, int(std::ceil(r.bottom())));
    double sum = 0, sum2 = 0;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const double px = x + 0.5, py = y + 0.5; // centro do pixel
            if (isPoly) {
                if (!poly.containsPoint(QPointF(px, py), Qt::OddEvenFill))
                    continue;
            } else if (m.type == Tool::Ellipse) {
                const double dx = (px - cx) / ax, dy = (py - cy) / ay;
                if (dx * dx + dy * dy > 1.0)
                    continue;
            } else if (!r.contains(px, py)) {
                continue;
            }
            const double v = img.valueAt(x, y);
            if (std::isnan(v))   // mapas calculados: pixel sem valor (fundo)
                continue;
            if (s.count == 0) {
                s.min = s.max = v;
            } else {
                s.min = std::min(s.min, v);
                s.max = std::max(s.max, v);
            }
            sum += v;
            sum2 += v * v;
            ++s.count;
            all.push_back(v);
        }
    }
    if (s.count > 0) {
        s.mean = sum / s.count;
        s.sd = s.count > 1 ? std::sqrt(std::max(0.0, (sum2 - sum * sum / s.count) / (s.count - 1))) : 0;
        QVector<double> sorted = all;
        const int mid = int(sorted.size()) / 2;
        std::nth_element(sorted.begin(), sorted.begin() + mid, sorted.end());
        s.median = sorted[mid];
        if (sorted.size() % 2 == 0) {
            const double lower = *std::max_element(sorted.begin(), sorted.begin() + mid);
            s.median = (s.median + lower) / 2;
        }
    }
    if (values)
        *values = std::move(all);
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
        if (m.spatial)
            out << num((m.w1 - m.w0).length()) + QStringLiteral(" mm (3D)");
        else if (m.pts.size() >= 2)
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
            const double w = r.width() * sx, h = r.height() * sy;
            if (m.type == Tool::Ellipse && std::abs(w - h) <= 0.005 * std::max(w, h))
                out << QStringLiteral("Ø ") + num(w) + unitLen;   // círculo
            else
                out << num(w) + QStringLiteral(" × ") + num(h) + unitLen;
        }
        break;
    }
    case Tool::Polygon:
        if (m.pts.size() >= 3) {
            const RoiStats s = roiStats(m, img);
            out << QStringLiteral("Área: ") + num(s.areaMm2 / areaDiv, 2) + unitArea;
            out << QStringLiteral("Perímetro: ") + num(pathLengthMm(smoothPath(m.pts, true), true, img)) + unitLen;
            if (s.count > 0) {
                out << QStringLiteral("Média: ") + num(s.mean) + u + QStringLiteral("  DP: ") + num(s.sd);
                out << QStringLiteral("Mín: ") + num(s.min, 0) + QStringLiteral("  Máx: ") + num(s.max, 0);
            }
        }
        break;
    case Tool::Freehand:
        if (m.pts.size() >= 3) {
            const RoiStats s = roiStats(m, img);
            out << QStringLiteral("Área: ") + num(s.areaMm2 / areaDiv, 2) + unitArea;
            out << QStringLiteral("Perímetro: ") + num(pathLengthMm(m.pts, true, img)) + unitLen;
            if (s.count > 0) {
                out << QStringLiteral("Média: ") + num(s.mean) + u + QStringLiteral("  DP: ") + num(s.sd);
                out << QStringLiteral("Mín: ") + num(s.min, 0) + QStringLiteral("  Máx: ") + num(s.max, 0);
            }
        }
        break;
    case Tool::Polyline:
        if (m.pts.size() >= 2)
            out << QStringLiteral("Comprimento: ") + num(pathLengthMm(smoothPath(m.pts, false), false, img)) + unitLen;
        break;
    case Tool::Bidimensional:
        if (m.pts.size() >= 4) {
            const double a = lengthMm(m.pts[0], m.pts[1], img), b = lengthMm(m.pts[2], m.pts[3], img);
            out << num(a) + QStringLiteral(" × ") + num(b) + unitLen;
        } else if (m.pts.size() >= 2) {
            out << num(lengthMm(m.pts[0], m.pts[1], img)) + unitLen;
        }
        break;
    case Tool::Probe:
        if (!m.pts.isEmpty()) {
            const int x = int(std::floor(m.pts[0].x())), y = int(std::floor(m.pts[0].y()));
            if (img.contains(x, y)) {
                if (img.isColor) {
                    const QColor c = img.color.pixelColor(x, y);
                    out << QStringLiteral("RGB %1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue());
                } else {
                    const double v = img.valueAt(x, y);
                    out << (std::isnan(v) ? QStringLiteral("sem valor") : num(v, 0) + u);
                }
            }
        }
        break;
    case Tool::Text:
        if (!m.text.isEmpty())
            out << m.text.split(QLatin1Char('\n'));
        break;
    default:
        break;
    }
    out << m.extra;
    return out;
}

QPointF perpendicularEnd(const QPointF& a, const QPointF& b, const QPointF& start, const QPointF& p,
                         const LoadedImage& img)
{
    const double sx = img.hasSpacing ? img.spacingX : 1, sy = img.hasSpacing ? img.spacingY : 1;
    const QPointF dir((b.x() - a.x()) * sx, (b.y() - a.y()) * sy);
    const double len = std::hypot(dir.x(), dir.y());
    if (len <= 0)
        return p;
    const QPointF perp(-dir.y() / len, dir.x() / len);
    const QPointF d((p.x() - start.x()) * sx, (p.y() - start.y()) * sy);
    const double t = d.x() * perp.x() + d.y() * perp.y();
    return QPointF(start.x() + perp.x() * t / sx, start.y() + perp.y() * t / sy);
}

void movePoint(Measurement& m, int index, const QPointF& p, const LoadedImage& img)
{
    if (index < 0 || index >= m.pts.size())
        return;
    if (m.type != Tool::Bidimensional || m.pts.size() < 4) {
        m.pts[index] = p;
        return;
    }
    if (index >= 2) {   // eixo curto: continua perpendicular ao longo, a outra ponta fica
        m.pts[index] = perpendicularEnd(m.pts[0], m.pts[1], m.pts[5 - index], p, img);
        return;
    }
    const double sx = img.hasSpacing ? img.spacingX : 1, sy = img.hasSpacing ? img.spacingY : 1;
    auto toMm = [&](const QPointF& q) { return QPointF(q.x() * sx, q.y() * sy); };
    auto toPx = [&](const QPointF& q) { return QPointF(q.x() / sx, q.y() / sy); };
    const QPointF a0 = toMm(m.pts[0]), b0 = toMm(m.pts[1]), s2 = toMm(m.pts[2]), s3 = toMm(m.pts[3]);
    const QPointF c = (s2 + s3) / 2;
    const QPointF ab = b0 - a0;
    const double len2 = QPointF::dotProduct(ab, ab);
    const double t = len2 > 0 ? QPointF::dotProduct(c - a0, ab) / len2 : 0.5;   // onde o curto cruza o longo
    const double l2 = QLineF(c, s2).length(), l3 = QLineF(c, s3).length();
    // lado do eixo de cada ponta do curto (sinal em relação à perpendicular antiga)
    const QPointF perp0 = len2 > 0 ? QPointF(-ab.y(), ab.x()) / std::sqrt(len2) : QPointF(0, 1);
    const double side2 = QPointF::dotProduct(s2 - c, perp0) >= 0 ? 1 : -1;
    m.pts[index] = p;
    const QPointF a = toMm(m.pts[0]), b = toMm(m.pts[1]), d = b - a;
    const double len = std::hypot(d.x(), d.y());
    if (len <= 0)
        return;
    const QPointF perp(-d.y() / len, d.x() / len);
    const QPointF cn = a + d * std::clamp(t, 0.0, 1.0);
    m.pts[2] = toPx(cn + perp * (side2 * l2));
    m.pts[3] = toPx(cn - perp * (side2 * l3));
}

QVector<QPointF> handles(const Measurement& m)
{
    if ((m.type == Tool::Ellipse || m.type == Tool::Rectangle) && m.pts.size() >= 2) {
        const QRectF r = QRectF(m.pts[0], m.pts[1]).normalized();
        const QPointF c = r.center();
        return {QPointF(r.left(), c.y()), QPointF(r.right(), c.y()), QPointF(c.x(), r.top()), QPointF(c.x(), r.bottom()), c};
    }
    if (m.type == Tool::Length && m.pts.size() >= 2)
        return {m.pts[0], m.pts[1], (m.pts[0] + m.pts[1]) / 2};
    if (m.type == Tool::Freehand && !m.pts.isEmpty())   // mão livre: só o centro (arrastar move o contorno)
        return {QPolygonF(m.pts).boundingRect().center()};
    return m.pts;
}

QPointF squareCorner(const QPointF& start, const QPointF& p, const LoadedImage& img)
{
    const double sx = img.hasSpacing ? img.spacingX : 1, sy = img.hasSpacing ? img.spacingY : 1;
    const double dx = (p.x() - start.x()) * sx, dy = (p.y() - start.y()) * sy;
    const double side = std::max(std::abs(dx), std::abs(dy));
    return QPointF(start.x() + (dx < 0 ? -side : side) / sx, start.y() + (dy < 0 ? -side : side) / sy);
}

void moveHandle(Measurement& m, int index, const QPointF& p, const LoadedImage& img, bool circle)
{
    const QVector<QPointF> h = handles(m);
    if (index < 0 || index >= h.size())
        return;
    const bool box = (m.type == Tool::Ellipse || m.type == Tool::Rectangle) && m.pts.size() >= 2;
    const bool line = m.type == Tool::Length && m.pts.size() >= 2;
    if ((box && index == 4) || (line && index == 2) || m.type == Tool::Freehand) {   // mover a medida inteira
        const QPointF d = p - h[index];
        for (QPointF& q : m.pts)
            q += d;
        if (m.spatial) {
            const Vec3 shift = img.rowDir * (d.x() * img.spacingX) + img.colDir * (d.y() * img.spacingY);
            m.w0 = m.w0 + shift;
            m.w1 = m.w1 + shift;
        }
        return;
    }
    if (!box) {
        if (m.spatial && index < 2) {   // o ponto anda no próprio corte, mantendo a profundidade
            const QPointF d = p - m.pts[index];
            Vec3& w = index == 0 ? m.w0 : m.w1;
            w = w + img.rowDir * (d.x() * img.spacingX) + img.colDir * (d.y() * img.spacingY);
        }
        movePoint(m, index, p, img);
        return;
    }
    QRectF r = QRectF(m.pts[0], m.pts[1]).normalized();
    const double sx = img.hasSpacing ? img.spacingX : 1, sy = img.hasSpacing ? img.spacingY : 1;
    if (circle) {   // mesmo raio (mm) nos dois eixos, centro fixo
        const QPointF c = r.center();
        const double rad = std::max(0.5 * std::min(sx, sy),
                                    index < 2 ? std::abs(p.x() - c.x()) * sx : std::abs(p.y() - c.y()) * sy);
        r = QRectF(c.x() - rad / sx, c.y() - rad / sy, 2 * rad / sx, 2 * rad / sy);
    } else {
        switch (index) {
        case 0: r.setLeft(p.x()); break;
        case 1: r.setRight(p.x()); break;
        case 2: r.setTop(p.y()); break;
        case 3: r.setBottom(p.y()); break;
        }
        r = r.normalized();
    }
    m.pts[0] = r.topLeft();
    m.pts[1] = r.bottomRight();
}

void refresh(Measurement& m, const LoadedImage& img)
{
    m.summary = describe(m, img);
    m.diametersMm = diameters(m, img);
}

std::vector<double> diameters(const Measurement& m, const LoadedImage& img)
{
    if (m.spatial)
        return {(m.w1 - m.w0).length()};
    if (m.type == Tool::Length && m.pts.size() >= 2)
        return {lengthMm(m.pts[0], m.pts[1], img)};
    if (m.type == Tool::Bidimensional && m.pts.size() >= 4)
        return {lengthMm(m.pts[0], m.pts[1], img), lengthMm(m.pts[2], m.pts[3], img)};
    return {};
}

double ellipsoidVolumeMl(double a, double b, double c)
{
    return M_PI / 6.0 * a * b * c / 1000.0;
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

namespace {
quint64 s_selectedSeq = 0;
std::optional<MeasurementStore::Clip> s_clip;
}

quint64 MeasurementStore::selected()
{
    return s_selectedSeq;
}

void MeasurementStore::setSelected(quint64 seq)
{
    s_selectedSeq = seq;
}

void MeasurementStore::setClipboard(const Clip& c)
{
    s_clip = c;
}

const MeasurementStore::Clip* MeasurementStore::clipboard()
{
    return s_clip ? &*s_clip : nullptr;
}

Measurement measure::transferTo(const Measurement& m, const LoadedImage& from, const LoadedImage& to, bool sameFrame,
                                bool sameImage)
{
    Measurement out = m;
    out.seq = 0;
    out.imageKey.clear();
    out.name.clear();
    out.priorText.clear();
    out.extra.clear();
    out.summary.clear();
    std::function<QPointF(const QPointF&)> map;
    const bool geo = from.hasOrientation && from.hasPosition && from.hasSpacing && to.hasOrientation
                     && to.hasPosition && to.hasSpacing;
    const Vec3 nFrom = from.rowDir.cross(from.colDir).normalized(), nTo = to.rowDir.cross(to.colDir).normalized();
    if (sameImage) {
        map = [](const QPointF& p) { return p + QPointF(8, 8); };
    } else if (geo && sameFrame && std::abs(nFrom.dot(nTo)) > 0.99) {
        // mesma posição do paciente, projetada no plano de destino
        map = [&from, &to](const QPointF& p) {
            const Vec3 w = from.position + from.rowDir * (p.x() * from.spacingX) + from.colDir * (p.y() * from.spacingY);
            const Vec3 d = w - to.position;
            return QPointF(d.dot(to.rowDir) / to.spacingX, d.dot(to.colDir) / to.spacingY);
        };
    } else {
        // mesmo tamanho em mm, mesma posição relativa (centro da medida na mesma fração da imagem)
        const double fx = from.hasSpacing ? from.spacingX : 1, fy = from.hasSpacing ? from.spacingY : 1;
        const double tx = to.hasSpacing ? to.spacingX : 1, ty = to.hasSpacing ? to.spacingY : 1;
        QPointF c;
        for (const QPointF& p : m.pts)
            c += p;
        if (!m.pts.isEmpty())
            c /= m.pts.size();
        const QPointF cTo(c.x() / std::max(1, from.width) * to.width, c.y() / std::max(1, from.height) * to.height);
        map = [=](const QPointF& p) {
            return cTo + QPointF((p.x() - c.x()) * fx / tx, (p.y() - c.y()) * fy / ty);
        };
    }
    if (m.spatial && geo && m.pts.size() >= 2) {   // 3D: mantém a profundidade de cada ponto em relação ao corte
        const auto move = [&](const Vec3& w, const QPointF& p) {
            return measure::toWorld(map(p), to) + nTo * (w - from.position).dot(nFrom);
        };
        out.w0 = move(m.w0, m.pts[0]);
        out.w1 = move(m.w1, m.pts[1]);
    }
    for (QPointF& p : out.pts)
        p = map(p);
    for (QLineF& l : out.outline)
        l = QLineF(map(l.p1()), map(l.p2()));
    return out;
}

void MeasurementStore::add(const QString& key, Measurement m)
{
    static quint64 seq = 0;
    m.seq = ++seq;
    m.imageKey = key;
    storeMap()[key].append(m);
    emit MeasurementNotifier::instance().changed();
}

void MeasurementStore::removeAt(const QString& key, int index)
{
    auto& list = storeMap()[key];
    if (index >= 0 && index < list.size()) {
        list.removeAt(index);
        emit MeasurementNotifier::instance().changed();
    }
}

void MeasurementStore::clearImage(const QString& key)
{
    storeMap()[key].clear();
    emit MeasurementNotifier::instance().changed();
}

void MeasurementStore::clearAll()
{
    storeMap().clear();
    emit MeasurementNotifier::instance().changed();
}

QVector<Measurement> MeasurementStore::spatialOf(const QString& seriesUid)
{
    QVector<Measurement> out;
    for (const auto& list : std::as_const(storeMap()))
        for (const Measurement& m : list)
            if (m.spatial && m.seriesUid == seriesUid)
                out << m;
    return out;
}

bool MeasurementStore::removeBySeq(quint64 seq)
{
    const Measurement* m = bySeq(seq);
    if (!m)
        return false;
    const QString key = m->imageKey;
    const auto& list = storeMap()[key];
    for (int i = 0; i < list.size(); ++i)
        if (list[i].seq == seq) {
            removeAt(key, i);
            return true;
        }
    return false;
}

Measurement* MeasurementStore::bySeq(quint64 seq)
{
    for (auto& list : storeMap())
        for (Measurement& m : list)
            if (m.seq == seq)
                return &m;
    return nullptr;
}

QVector<Measurement> MeasurementStore::all()
{
    QVector<Measurement> out;
    for (const auto& list : std::as_const(storeMap()))
        out += list;
    std::sort(out.begin(), out.end(), [](const Measurement& a, const Measurement& b) { return a.seq < b.seq; });
    return out;
}

MeasurementNotifier& MeasurementNotifier::instance()
{
    static MeasurementNotifier n;
    return n;
}

namespace measure {

QJsonArray toJson(const QVector<Measurement>& list)
{
    QJsonArray out;
    auto pointsToJson = [](const QVector<QPointF>& pts) {
        QJsonArray a;
        for (const QPointF& p : pts) {
            a.append(p.x());
            a.append(p.y());
        }
        return a;
    };
    for (const Measurement& m : list) {
        QJsonObject o;
        o[QStringLiteral("tipo")] = int(m.type);
        o[QStringLiteral("pontos")] = pointsToJson(m.pts);
        o[QStringLiteral("imagem")] = m.imageKey;
        o[QStringLiteral("contexto")] = m.context;
        o[QStringLiteral("resumo")] = QJsonArray::fromStringList(m.summary);
        o[QStringLiteral("extra")] = QJsonArray::fromStringList(m.extra);
        QJsonArray d;
        for (double v : m.diametersMm)
            d.append(v);
        o[QStringLiteral("diametros")] = d;
        QVector<QPointF> outline;
        for (const QLineF& l : m.outline)
            outline << l.p1() << l.p2();
        o[QStringLiteral("contorno")] = pointsToJson(outline);
        o[QStringLiteral("texto")] = m.text;
        if (!m.name.isEmpty())
            o[QStringLiteral("nome")] = m.name;
        if (!m.priorText.isEmpty())
            o[QStringLiteral("anterior")] = m.priorText;
        if (m.spatial) {
            o[QStringLiteral("pontos3d")] = QJsonArray{m.w0.x, m.w0.y, m.w0.z, m.w1.x, m.w1.y, m.w1.z};
            o[QStringLiteral("serie")] = m.seriesUid;
        }
        if (!m.labelOffset.isNull())
            o[QStringLiteral("rotulo")] = QJsonArray{m.labelOffset.x(), m.labelOffset.y()};
        out.append(o);
    }
    return out;
}

QVector<Measurement> fromJson(const QJsonArray& arr)
{
    QVector<Measurement> out;
    auto pointsFromJson = [](const QJsonArray& a) {
        QVector<QPointF> pts;
        for (int i = 0; i + 1 < a.size(); i += 2)
            pts << QPointF(a[i].toDouble(), a[i + 1].toDouble());
        return pts;
    };
    auto strings = [](const QJsonArray& a) {
        QStringList l;
        for (const QJsonValue& v : a)
            l << v.toString();
        return l;
    };
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        const int t = o.value(QStringLiteral("tipo")).toInt(-1);
        if (t < 0 || t > int(Tool::Freehand))
            continue;
        Measurement m(Tool(t), pointsFromJson(o.value(QStringLiteral("pontos")).toArray()));
        m.imageKey = o.value(QStringLiteral("imagem")).toString();
        if (m.imageKey.isEmpty() || m.pts.isEmpty())
            continue;
        m.context = o.value(QStringLiteral("contexto")).toString();
        m.name = o.value(QStringLiteral("nome")).toString();
        m.priorText = o.value(QStringLiteral("anterior")).toString();
        m.summary = strings(o.value(QStringLiteral("resumo")).toArray());
        m.extra = strings(o.value(QStringLiteral("extra")).toArray());
        for (const QJsonValue& d : o.value(QStringLiteral("diametros")).toArray())
            m.diametersMm.push_back(d.toDouble());
        const QVector<QPointF> outline = pointsFromJson(o.value(QStringLiteral("contorno")).toArray());
        for (int i = 0; i + 1 < outline.size(); i += 2)
            m.outline << QLineF(outline[i], outline[i + 1]);
        m.text = o.value(QStringLiteral("texto")).toString();
        const QJsonArray w = o.value(QStringLiteral("pontos3d")).toArray();
        if (w.size() == 6 && m.pts.size() >= 2) {
            m.spatial = true;
            m.w0 = Vec3(w[0].toDouble(), w[1].toDouble(), w[2].toDouble());
            m.w1 = Vec3(w[3].toDouble(), w[4].toDouble(), w[5].toDouble());
            m.seriesUid = o.value(QStringLiteral("serie")).toString();
        }
        const QJsonArray lo = o.value(QStringLiteral("rotulo")).toArray();
        if (lo.size() == 2)
            m.labelOffset = QPointF(lo[0].toDouble(), lo[1].toDouble());
        out << m;
    }
    return out;
}

} // namespace measure
