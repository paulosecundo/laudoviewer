#include "LesionMeasure.h"
#include <QLocale>
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>

namespace lesion {

namespace {

double median(std::vector<double> v)
{
    if (v.empty())
        return 0;
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return v[v.size() / 2];
}

// Autovalores e autovetores de uma matriz simétrica 3×3 (Jacobi)
void eigenSym3(double a[3][3], double val[3], Vec3 vec[3])
{
    double v[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int sweep = 0; sweep < 50; ++sweep) {
        const double off = std::abs(a[0][1]) + std::abs(a[0][2]) + std::abs(a[1][2]);
        if (off < 1e-12)
            break;
        for (int p = 0; p < 2; ++p)
            for (int q = p + 1; q < 3; ++q) {
                if (std::abs(a[p][q]) < 1e-15)
                    continue;
                const double theta = (a[q][q] - a[p][p]) / (2 * a[p][q]);
                const double t = (theta >= 0 ? 1 : -1) / (std::abs(theta) + std::sqrt(theta * theta + 1));
                const double c = 1 / std::sqrt(t * t + 1), s = t * c;
                for (int k = 0; k < 3; ++k) {   // colunas p e q
                    const double akp = a[k][p], akq = a[k][q];
                    a[k][p] = c * akp - s * akq;
                    a[k][q] = s * akp + c * akq;
                }
                for (int k = 0; k < 3; ++k) {   // linhas p e q
                    const double apk = a[p][k], aqk = a[q][k];
                    a[p][k] = c * apk - s * aqk;
                    a[q][k] = s * apk + c * aqk;
                }
                for (int k = 0; k < 3; ++k) {
                    const double vkp = v[k][p], vkq = v[k][q];
                    v[k][p] = c * vkp - s * vkq;
                    v[k][q] = s * vkp + c * vkq;
                }
            }
    }
    for (int i = 0; i < 3; ++i) {
        val[i] = a[i][i];
        vec[i] = Vec3(v[0][i], v[1][i], v[2][i]);
    }
}

double cross2(const QPointF& o, const QPointF& a, const QPointF& b)
{
    return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
}

} // namespace

double longestDiameter(const std::vector<QPointF>& pts, double sx, double sy, QPointF* a, QPointF* b)
{
    if (pts.size() < 2)
        return 0;
    // casco convexo (cadeia monótona) em mm, depois força bruta nos vértices
    std::vector<QPointF> p;
    p.reserve(pts.size());
    for (const QPointF& q : pts)
        p.emplace_back(q.x() * sx, q.y() * sy);
    std::sort(p.begin(), p.end(), [](const QPointF& l, const QPointF& r) {
        return l.x() < r.x() || (l.x() == r.x() && l.y() < r.y());
    });
    p.erase(std::unique(p.begin(), p.end()), p.end());
    std::vector<QPointF> h(2 * p.size());
    size_t k = 0;
    for (size_t i = 0; i < p.size(); ++i) {
        while (k >= 2 && cross2(h[k - 2], h[k - 1], p[i]) <= 0)
            --k;
        h[k++] = p[i];
    }
    for (size_t i = p.size() - 1, t = k + 1; i > 0; --i) {
        while (k >= t && cross2(h[k - 2], h[k - 1], p[i - 1]) <= 0)
            --k;
        h[k++] = p[i - 1];
    }
    h.resize(k > 1 ? k - 1 : k);
    if (h.size() < 2)
        h = p;
    double best = -1;
    for (size_t i = 0; i < h.size(); ++i)
        for (size_t j = i + 1; j < h.size(); ++j) {
            const double d = std::hypot(h[i].x() - h[j].x(), h[i].y() - h[j].y());
            if (d > best) {
                best = d;
                *a = QPointF(h[i].x() / sx, h[i].y() / sy);
                *b = QPointF(h[j].x() / sx, h[j].y() / sy);
            }
        }
    return std::max(0.0, best);
}

Result measure(const Volume& vol, const Params& p)
{
    Result r;
    auto fail = [&r](const QString& msg) {
        r.ok = false;
        r.error = msg;
        return r;
    };
    if (vol.slices.empty() || vol.z.size() != vol.slices.size())
        return fail(QStringLiteral("Volume vazio."));
    const double sx = vol.sx, sy = vol.sy;
    const double zs = (p.seed - vol.origins.front()).dot(vol.normal);
    int k0 = 0;
    for (size_t i = 1; i < vol.z.size(); ++i)
        if (std::abs(vol.z[i] - zs) < std::abs(vol.z[k0] - zs))
            k0 = int(i);
    const Vec3 d0 = p.seed - vol.origins[k0];
    const int cx = int(std::floor(d0.dot(vol.row) / sx)), cy = int(std::floor(d0.dot(vol.col) / sy));
    if (std::abs(vol.z[k0] - zs) > std::max(vol.sliceGap, 1e-3) || cx < 0 || cy < 0 || cx >= vol.nx || cy >= vol.ny)
        return fail(QStringLiteral("O ponto está fora do volume."));

    // caixa em volta da semente que contém a esfera limite
    const double rad = std::max(5.0, p.maxDiameterMm / 2);
    const int x0 = std::max(0, int(std::floor(cx - rad / sx))), x1 = std::min(vol.nx - 1, int(std::ceil(cx + rad / sx)));
    const int y0 = std::max(0, int(std::floor(cy - rad / sy))), y1 = std::min(vol.ny - 1, int(std::ceil(cy + rad / sy)));
    int s0 = k0, s1 = k0;
    while (s0 > 0 && vol.z[k0] - vol.z[s0 - 1] <= rad)
        --s0;
    while (s1 + 1 < int(vol.z.size()) && vol.z[s1 + 1] - vol.z[k0] <= rad)
        ++s1;
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1, bd = s1 - s0 + 1;
    const size_t plane = size_t(bw) * bh;
    auto idx = [&](int k, int y, int x) { return size_t(k - s0) * plane + size_t(y - y0) * bw + size_t(x - x0); };
    std::vector<float> val(plane * bd, vol.background);
    for (int k = s0; k <= s1; ++k) {
        const LoadedImage& img = *vol.slices[k];
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const double v = img.contains(x, y) ? img.valueAt(x, y) : vol.background;
                val[idx(k, y, x)] = std::isfinite(v) ? float(v) : vol.background;
            }
    }
    auto inSphere = [&](int k, int y, int x, double margin) {
        const double dx = (x - cx) * sx, dy = (y - cy) * sy, dz = vol.z[k] - vol.z[k0];
        return dx * dx + dy * dy + dz * dz <= (rad - margin) * (rad - margin);
    };

    // valor no centro: mediana numa vizinhança de ~3 mm (robusta a ruído)
    std::vector<double> core;
    const int rx = std::max(1, int(std::lround(3 / sx))), ry = std::max(1, int(std::lround(3 / sy)));
    for (int k = std::max(s0, k0 - 1); k <= std::min(s1, k0 + 1); ++k) {
        if (std::abs(vol.z[k] - vol.z[k0]) > 3.01)
            continue;
        for (int y = std::max(y0, cy - ry); y <= std::min(y1, cy + ry); ++y)
            for (int x = std::max(x0, cx - rx); x <= std::min(x1, cx + rx); ++x) {
                const double dx = (x - cx) * sx, dy = (y - cy) * sy;
                if (dx * dx + dy * dy <= 9.01 || (x == cx && y == cy))
                    core.push_back(val[idx(k, y, x)]);
            }
    }
    std::sort(core.begin(), core.end());
    const bool manualRef = std::isfinite(p.referenceValue);
    r.measuredCenter = core[core.size() / 2];
    const double med = manualRef ? p.referenceValue : r.measuredCenter;
    const double sd = core.size() >= 8 ? (core[core.size() * 3 / 4] - core[core.size() / 4]) / 1.349 : 0;
    r.center = med;
    r.manualReference = manualRef;

    // contraste: raios em 3D a partir da semente; em cada um, o primeiro trecho que se afasta do centro
    const double noise = std::max({2.5 * sd, 0.05 * std::abs(med), 8.0});
    const double step = 0.5 * std::min(sx, sy);
    std::vector<double> contrasts;
    int rays = 0;
    const Vec3 c0 = vol.origins[k0] + vol.row * (cx * sx) + vol.col * (cy * sy);
    for (int el = -2; el <= 2; ++el) {
        const double phi = el * M_PI / 6;   // −60° a +60°
        const int nAz = el == 0 ? 16 : 8;
        for (int a = 0; a < nAz; ++a) {
            const double th = 2 * M_PI * a / nAz;
            const Vec3 dir = vol.row * (std::cos(phi) * std::cos(th)) + vol.col * (std::cos(phi) * std::sin(th)) +
                             vol.normal * std::sin(phi);
            ++rays;
            std::vector<double> prof;
            for (double t = step; t <= rad; t += step) {
                bool inside = false;
                const float v = vol.sample(c0 + dir * t, &inside);
                if (!inside)
                    break;
                prof.push_back(v);
            }
            const int skipEdge = int(std::ceil(2.0 / step)), span = int(std::ceil(4.0 / step));
            for (size_t i = 0; i + 2 < prof.size(); ++i) {
                if (std::abs(prof[i] - med) > noise && std::abs(prof[i + 1] - med) > noise &&
                    std::abs(prof[i + 2] - med) > noise) {
                    std::vector<double> out;
                    for (size_t j = i + skipEdge; j < prof.size() && j < i + skipEdge + span; ++j)
                        out.push_back(prof[j]);
                    if (out.empty())
                        out.assign(prof.begin() + i, prof.end());
                    contrasts.push_back(std::abs(median(out) - med));
                    break;
                }
            }
        }
    }
    if (int(contrasts.size()) * 3 < rays)
        return fail(QStringLiteral("Não encontrei a borda da lesão em até %1 mm do ponto: aumente o diâmetro "
                                   "máximo ou clique no centro da lesão.")
                        .arg(QLocale(QLocale::Portuguese, QLocale::Brazil).toString(p.maxDiameterMm, 'f', 0)));
    r.contrast = median(contrasts);
    const double frac = std::clamp(p.edgeFraction, 0.1, 0.9);
    double tol = p.tolerance > 0 ? p.tolerance : std::max(r.contrast * frac, 2.0 * sd);

    // crescimento de região 6-conexo dentro da esfera; se vazar até a borda, aperta a tolerância
    std::vector<uint8_t> mask;
    const double edgeMargin = std::max({sx, sy, vol.sliceGap});
    for (int attempt = 0; attempt < 6; ++attempt) {
        mask.assign(plane * bd, 0);
        std::deque<std::array<int, 3>> q;
        auto ok = [&](int k, int y, int x) {
            return std::abs(val[idx(k, y, x)] - med) <= tol && inSphere(k, y, x, 0);
        };
        // sementes: 3 × 3 pixels no ponto (com referência manual, a vizinhança de ~3 mm, já que o ponto clicado
        // pode não ter o valor escolhido)
        const int gy = manualRef ? ry : 1, gx = manualRef ? rx : 1;
        for (int y = std::max(y0, cy - gy); y <= std::min(y1, cy + gy); ++y)
            for (int x = std::max(x0, cx - gx); x <= std::min(x1, cx + gx); ++x)
                if (ok(k0, y, x)) {
                    mask[idx(k0, y, x)] = 1;
                    q.push_back({k0, y, x});
                }
        bool touches = false;
        while (!q.empty()) {
            const auto [k, y, x] = q.front();
            q.pop_front();
            if (!inSphere(k, y, x, edgeMargin))
                touches = true;
            static const int nb[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
            for (const auto& n : nb) {
                const int kk = k + n[0], yy = y + n[1], xx = x + n[2];
                if (kk < s0 || kk > s1 || yy < y0 || yy > y1 || xx < x0 || xx > x1)
                    continue;
                const size_t i = idx(kk, yy, xx);
                if (!mask[i] && ok(kk, yy, xx)) {
                    mask[i] = 1;
                    q.push_back({kk, yy, xx});
                }
            }
        }
        r.touchesLimit = touches;
        if (!touches || p.tolerance > 0 || tol * 0.8 < std::max(1.5 * sd, 1.0))
            break;
        tol *= 0.8;
    }
    r.tolerance = tol;

    // preenche buracos (calcificações, necrose, vasos) corte a corte
    for (int k = s0; k <= s1; ++k) {
        std::vector<uint8_t> outside(plane, 0);
        std::deque<std::pair<int, int>> q;
        auto seedOut = [&](int y, int x) {
            const size_t i = size_t(y - y0) * bw + (x - x0);
            if (!outside[i] && !mask[idx(k, y, x)]) {
                outside[i] = 1;
                q.push_back({y, x});
            }
        };
        for (int x = x0; x <= x1; ++x) {
            seedOut(y0, x);
            seedOut(y1, x);
        }
        for (int y = y0; y <= y1; ++y) {
            seedOut(y, x0);
            seedOut(y, x1);
        }
        while (!q.empty()) {
            const auto [y, x] = q.front();
            q.pop_front();
            if (y > y0) seedOut(y - 1, x);
            if (y < y1) seedOut(y + 1, x);
            if (x > x0) seedOut(y, x - 1);
            if (x < x1) seedOut(y, x + 1);
        }
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                if (!outside[size_t(y - y0) * bw + (x - x0)])
                    mask[idx(k, y, x)] = 1;
    }

    // volume, densidade, extensão e momentos para os eixos 3D
    auto thick = [&](int k) {
        const auto& z = vol.z;
        if (z.size() < 2)
            return std::max(0.1, vol.slices[0]->sliceThickness > 0 ? vol.slices[0]->sliceThickness : 1.0);
        if (k == 0)
            return z[1] - z[0];
        if (k + 1 == int(z.size()))
            return z[k] - z[k - 1];
        return (z[k + 1] - z[k - 1]) / 2;
    };
    double volMm3 = 0, sum = 0;
    Vec3 mean;
    std::vector<Vec3> pts;
    for (int k = s0; k <= s1; ++k)
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                if (mask[idx(k, y, x)]) {
                    volMm3 += sx * sy * thick(k);
                    sum += val[idx(k, y, x)];
                    const Vec3 w = vol.origins[k] + vol.row * ((x + 0.5) * sx) + vol.col * ((y + 0.5) * sy);
                    pts.push_back(w);
                    mean = mean + w;
                    if (r.firstSlice < 0)
                        r.firstSlice = k;
                    r.lastSlice = k;
                }
    r.voxels = int(pts.size());
    if (r.voxels < 3)
        return fail(QStringLiteral("A região encontrada é pequena demais: clique no centro da lesão."));
    r.volumeMl = volMm3 / 1000;
    r.meanValue = sum / r.voxels;
    r.ccMm = r.firstSlice == r.lastSlice
                 ? thick(r.firstSlice)
                 : vol.z[r.lastSlice] - vol.z[r.firstSlice] + (thick(r.firstSlice) + thick(r.lastSlice)) / 2;

    mean = mean * (1.0 / r.voxels);
    double cov[3][3] = {};
    for (const Vec3& w : pts) {
        const double d[3] = {w.x - mean.x, w.y - mean.y, w.z - mean.z};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                cov[i][j] += d[i] * d[j];
    }
    double ev[3];
    Vec3 evec[3];
    eigenSym3(cov, ev, evec);
    const double gap = vol.z.size() > 1 ? vol.sliceGap : thick(0);
    std::array<std::pair<double, Vec3>, 3> ax;
    for (int i = 0; i < 3; ++i) {
        const Vec3 e = evec[i].normalized();
        double lo = 1e300, hi = -1e300;
        for (const Vec3& w : pts) {
            const double t = (w - mean).dot(e);
            lo = std::min(lo, t);
            hi = std::max(hi, t);
        }
        const double voxelExtent = std::abs(e.dot(vol.row)) * sx + std::abs(e.dot(vol.col)) * sy +
                                   std::abs(e.dot(vol.normal)) * gap;
        ax[i] = {hi - lo + voxelExtent, e};
    }
    std::sort(ax.begin(), ax.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (int i = 0; i < 3; ++i) {
        r.axesMm[i] = ax[i].first;
        r.axes[i] = ax[i].second;
    }

    // eixo longo por corte (pontos médios das bordas dos pixels) e eixo curto perpendicular
    auto at = [&](int k, double px, double py) {
        const int x = int(std::floor(px)), y = int(std::floor(py));
        return x >= x0 && x <= x1 && y >= y0 && y <= y1 && mask[idx(k, y, x)];
    };
    for (int k = r.firstSlice; k <= r.lastSlice; ++k) {
        std::vector<QPointF> edge;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                if (!mask[idx(k, y, x)])
                    continue;
                if (!at(k, x - 1, y)) edge.emplace_back(x, y + 0.5);
                if (!at(k, x + 1, y)) edge.emplace_back(x + 1, y + 0.5);
                if (!at(k, x, y - 1)) edge.emplace_back(x + 0.5, y);
                if (!at(k, x, y + 1)) edge.emplace_back(x + 0.5, y + 1);
            }
        QPointF a, b;
        const double len = longestDiameter(edge, sx, sy, &a, &b);
        if (len > r.longMm) {
            r.longMm = len;
            r.longA = a;
            r.longB = b;
            r.bestSlice = k;
        }
    }
    {
        const int k = r.bestSlice;
        const double ux = (r.longB.x() - r.longA.x()) * sx, uy = (r.longB.y() - r.longA.y()) * sy;
        const double ul = std::hypot(ux, uy);
        if (ul > 0) {
            const double nx = -uy / ul, ny = ux / ul;   // perpendicular em mm
            const double st = 0.25 * std::min(sx, sy);
            for (double t = 0; t <= ul; t += 0.5 * std::min(sx, sy)) {
                const double pxm = r.longA.x() * sx + ux / ul * t, pym = r.longA.y() * sy + uy / ul * t;
                if (!at(k, pxm / sx, pym / sy))
                    continue;
                double plus = 0, minus = 0;
                while (at(k, (pxm + nx * (plus + st)) / sx, (pym + ny * (plus + st)) / sy))
                    plus += st;
                while (at(k, (pxm - nx * (minus + st)) / sx, (pym - ny * (minus + st)) / sy))
                    minus += st;
                const double chord = plus + minus + st;   // meia amostra de cada lado até a borda
                if (chord > r.shortMm) {
                    r.shortMm = chord;
                    r.shortA = QPointF((pxm + nx * (plus + st / 2)) / sx, (pym + ny * (plus + st / 2)) / sy);
                    r.shortB = QPointF((pxm - nx * (minus + st / 2)) / sx, (pym - ny * (minus + st / 2)) / sy);
                }
            }
        }
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                if (!mask[idx(k, y, x)])
                    continue;
                if (!at(k, x - 1, y)) r.outline.emplace_back(x, y, x, y + 1);
                if (!at(k, x + 1, y)) r.outline.emplace_back(x + 1, y, x + 1, y + 1);
                if (!at(k, x, y - 1)) r.outline.emplace_back(x, y, x + 1, y);
                if (!at(k, x, y + 1)) r.outline.emplace_back(x, y + 1, x + 1, y + 1);
            }
    }
    r.ok = true;
    return r;
}

QStringList describe(const Result& r, const QString& unit)
{
    const QLocale br(QLocale::Portuguese, QLocale::Brazil);
    auto mm = [&](double v) { return br.toString(v, 'f', 1); };
    QStringList out;
    out << QStringLiteral("Volume: %1 mL").arg(br.toString(r.volumeMl, 'f', r.volumeMl < 10 ? 2 : 1));
    out << QStringLiteral("Eixos 3D: %1 × %2 × %3 mm").arg(mm(r.axesMm[0]), mm(r.axesMm[1]), mm(r.axesMm[2]));
    out << QStringLiteral("Craniocaudal: %1 mm").arg(mm(r.ccMm));
    out << QStringLiteral("Média: %1%2").arg(br.toString(r.meanValue, 'f', 0),
                                              unit.isEmpty() ? QString() : QStringLiteral(" ") + unit);
    if (r.manualReference)
        out << QStringLiteral("Referência ajustada: %1%2").arg(br.toString(r.center, 'f', 0),
                                                              unit.isEmpty() ? QString() : QStringLiteral(" ") + unit);
    if (r.touchesLimit)
        out << QStringLiteral("Atenção: a região atingiu o limite; confira a borda");
    return out;
}

} // namespace lesion
