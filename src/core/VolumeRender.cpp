#include "VolumeRender.h"

#include <QtConcurrent/QtConcurrentMap>
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

// ---------------------------------------------------------------- grade

Vec3 VolumeGrid::boxMax() const
{
    return origin + Vec3(nx - 1, ny - 1, nz - 1) * spacing;
}

Vec3 VolumeGrid::center() const
{
    return (boxMin() + boxMax()) * 0.5;
}

float VolumeGrid::toQ(float v) const
{
    if (vmax <= vmin)
        return 0;
    return std::clamp((v - vmin) / (vmax - vmin) * 65535.0f, 0.0f, 65535.0f);
}

float VolumeGrid::sampleQ(double gx, double gy, double gz) const
{
    if (gx < 0 || gy < 0 || gz < 0 || gx > nx - 1 || gy > ny - 1 || gz > nz - 1)
        return -1;
    const int x0 = std::min(int(gx), nx - 2 < 0 ? 0 : nx - 2);
    const int y0 = std::min(int(gy), ny - 2 < 0 ? 0 : ny - 2);
    const int z0 = std::min(int(gz), nz - 2 < 0 ? 0 : nz - 2);
    const int x1 = std::min(x0 + 1, nx - 1), y1 = std::min(y0 + 1, ny - 1), z1 = std::min(z0 + 1, nz - 1);
    const float fx = float(gx - x0), fy = float(gy - y0), fz = float(gz - z0);
    auto at = [this](int x, int y, int z) { return float(data[(size_t(z) * ny + y) * nx + x]); };
    const float c00 = at(x0, y0, z0) + (at(x1, y0, z0) - at(x0, y0, z0)) * fx;
    const float c10 = at(x0, y1, z0) + (at(x1, y1, z0) - at(x0, y1, z0)) * fx;
    const float c01 = at(x0, y0, z1) + (at(x1, y0, z1) - at(x0, y0, z1)) * fx;
    const float c11 = at(x0, y1, z1) + (at(x1, y1, z1) - at(x0, y1, z1)) * fx;
    const float c0 = c00 + (c10 - c00) * fy;
    const float c1 = c01 + (c11 - c01) * fy;
    return c0 + (c1 - c0) * fz;
}

float VolumeGrid::valueAt(const Vec3& p) const
{
    const Vec3 g = (p - origin) * (1.0 / spacing);
    const float q = sampleQ(g.x, g.y, g.z);
    return q < 0 ? vmin : toValue(q);
}

GridPtr vr::buildGrid(const Volume& vol, int maxDim, std::atomic<int>* progress)
{
    auto g = std::make_shared<VolumeGrid>();
    Vec3 c[8];
    vol.corners(c);
    Vec3 lo(1e18, 1e18, 1e18), hi(-1e18, -1e18, -1e18);
    for (const Vec3& p : c) {
        lo = Vec3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
        hi = Vec3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
    }
    const Vec3 ext = hi - lo;
    const double maxExt = std::max({ext.x, ext.y, ext.z, 1.0});
    const double base = std::max(0.2, std::min({vol.sx, vol.sy, vol.sliceGap}));
    g->spacing = std::max(base, maxExt / std::max(2, maxDim - 1));
    g->nx = std::max(2, int(std::floor(ext.x / g->spacing)) + 1);
    g->ny = std::max(2, int(std::floor(ext.y / g->spacing)) + 1);
    g->nz = std::max(2, int(std::floor(ext.z / g->spacing)) + 1);
    g->origin = lo;
    g->modality = vol.source ? vol.source->modality : QString();

    float vmin = std::numeric_limits<float>::max(), vmax = std::numeric_limits<float>::lowest();
    for (const ImagePtr& s : vol.slices) {
        vmin = std::min(vmin, s->minValue);
        vmax = std::max(vmax, s->maxValue);
    }
    if (!(vmax > vmin))
        vmax = vmin + 1;
    g->vmin = vmin;
    g->vmax = vmax;
    g->data.assign(size_t(g->nx) * g->ny * g->nz, 0);

    // Histograma (só voxels dentro da aquisição) para os percentis
    constexpr int kBins = 4096;
    std::vector<std::array<int, kBins>> hist(size_t(g->nz));
    std::vector<int> zs(static_cast<size_t>(g->nz));
    std::iota(zs.begin(), zs.end(), 0);
    VolumeGrid* out = g.get();
    QtConcurrent::blockingMap(zs, [&](int z) {
        auto& h = hist[size_t(z)];
        h.fill(0);
        for (int y = 0; y < out->ny; ++y) {
            uint16_t* line = out->data.data() + (size_t(z) * out->ny + y) * out->nx;
            for (int x = 0; x < out->nx; ++x) {
                bool inside = false;
                const float v = vol.sample(out->origin + Vec3(x, y, z) * out->spacing, &inside);
                if (!inside)
                    continue;
                const uint16_t q = uint16_t(std::lround(out->toQ(v)));
                line[x] = q;
                ++h[q >> 4];
            }
        }
        if (progress)
            ++(*progress);
    });
    std::array<long long, kBins> total{};
    long long n = 0;
    for (const auto& h : hist)
        for (int i = 0; i < kBins; ++i) {
            total[size_t(i)] += h[size_t(i)];
            n += h[size_t(i)];
        }
    auto percentile = [&](double p) {
        const long long target = (long long)(p * double(n));
        long long acc = 0;
        for (int i = 0; i < kBins; ++i) {
            acc += total[size_t(i)];
            if (acc > target)
                return g->toValue(float(i * 16 + 8));
        }
        return g->vmax;
    };
    g->low = n ? percentile(0.01) : vmin;
    g->high = n ? percentile(0.995) : vmax;
    if (g->high <= g->low)
        g->high = g->low + 1;
    return g;
}

// ---------------------------------------------------------------- presets

const std::vector<vr::Preset>& vr::presets()
{
    static const std::vector<Preset> list = {
        {QStringLiteral("Ossos"), false, false, true,
         {{120, qRgb(200, 160, 110), 0.0}, {250, qRgb(225, 200, 160), 0.5}, {700, qRgb(245, 235, 210), 0.9},
          {3000, qRgb(255, 255, 250), 0.95}}},
        {QStringLiteral("Vasos (angio TC)"), false, false, true,
         {{90, qRgb(120, 20, 10), 0.0}, {160, qRgb(190, 50, 35), 0.25}, {300, qRgb(230, 110, 80), 0.7},
          {500, qRgb(250, 230, 210), 0.9}, {3000, qRgb(255, 255, 250), 0.95}}},
        {QStringLiteral("Pele"), false, false, true,
         {{-650, qRgb(200, 140, 110), 0.0}, {-350, qRgb(225, 170, 140), 0.6}, {200, qRgb(235, 190, 160), 0.8},
          {3000, qRgb(255, 245, 235), 0.9}}},
        {QStringLiteral("Tecidos moles"), false, false, true,
         {{-200, qRgb(150, 80, 60), 0.0}, {-50, qRgb(190, 120, 90), 0.02}, {60, qRgb(220, 150, 120), 0.06},
          {200, qRgb(240, 200, 170), 0.3}, {600, qRgb(255, 250, 240), 0.9}}},
        {QStringLiteral("Realce (RM, PET)"), true, false, true,
         {{0.25, qRgb(120, 60, 40), 0.0}, {0.5, qRgb(210, 130, 90), 0.15}, {0.8, qRgb(250, 220, 180), 0.6},
          {1.2, qRgb(255, 255, 255), 0.9}}},
        {QStringLiteral("MIP"), true, true, false,
         {{0.05, qRgb(0, 0, 0), 0}, {1.0, qRgb(255, 255, 255), 1}}},
    };
    return list;
}

int vr::defaultPreset(const QString& modality)
{
    return modality == QLatin1String("CT") ? 0 : 4;
}

QString vr::viewName(View v)
{
    switch (v) {
    case View::Anterior: return QStringLiteral("anterior");
    case View::Posterior: return QStringLiteral("posterior");
    case View::Right: return QStringLiteral("direita");
    case View::Left: return QStringLiteral("esquerda");
    case View::Superior: return QStringLiteral("superior");
    case View::Inferior: return QStringLiteral("inferior");
    }
    return {};
}

// ---------------------------------------------------------------- câmera

void vr::Camera::rotate(double dxRad, double dyRad)
{
    // Girar a câmera ao contrário do arrasto faz o objeto acompanhar o mouse
    right = mpr::rotate(right, up.normalized(), -dxRad).normalized();
    up = mpr::rotate(up, right, -dyRad).normalized();
    // reortogonaliza
    up = (up - right * right.dot(up)).normalized();
}

void vr::Camera::roll(double rad)
{
    const Vec3 d = dir();
    right = mpr::rotate(right, d, rad).normalized();
    up = mpr::rotate(up, d, rad).normalized();
}

vr::Camera vr::standardView(View v, const VolumeGrid& grid, int width, int height)
{
    Camera c;
    switch (v) {
    case View::Anterior: c.right = Vec3(1, 0, 0); c.up = Vec3(0, 0, 1); break;
    case View::Posterior: c.right = Vec3(-1, 0, 0); c.up = Vec3(0, 0, 1); break;
    case View::Right: c.right = Vec3(0, -1, 0); c.up = Vec3(0, 0, 1); break;
    case View::Left: c.right = Vec3(0, 1, 0); c.up = Vec3(0, 0, 1); break;
    case View::Superior: c.right = Vec3(-1, 0, 0); c.up = Vec3(0, -1, 0); break;
    case View::Inferior: c.right = Vec3(1, 0, 0); c.up = Vec3(0, -1, 0); break;
    }
    c.center = grid.center();
    const Vec3 ext = grid.boxMax() - grid.boxMin();
    c.mmPerPixel = std::max(0.01, ext.length() / std::max(1, std::min(width, height)) * 1.02);
    return c;
}

// ---------------------------------------------------------------- ray casting

namespace {

struct LutEntry {
    float r, g, b, a;   // cor 0..1 e opacidade por passo (já corrigida pelo tamanho do passo)
};

// Valor real de um ponto do preset (com o deslocamento do limiar)
// Valor real de um ponto do preset com o janelamento: a largura (scale) estica ou encolhe os pontos em torno do
// centro do preset e o nível (shift) desloca tudo
double pointValue(const vr::Preset& p, const VolumeGrid& g, double v, double shift, double scale = 1)
{
    if (!p.points.empty() && std::abs(scale - 1) > 1e-9) {
        const double c = (p.points.front().value + p.points.back().value) / 2;
        v = c + (v - c) * scale;
    }
    return p.relative ? g.low + (v + shift) * (g.high - g.low) : v + shift;
}

std::vector<LutEntry> buildLut(const vr::Preset& p, const VolumeGrid& g, double shift, double stepMm, double scale = 1)
{
    std::vector<LutEntry> lut(4096);
    const auto& pts = p.points;
    for (int i = 0; i < 4096; ++i) {
        const double v = g.toValue(float(i * 16 + 8));
        double r = 0, gg = 0, b = 0, op = 0;
        if (!pts.empty()) {
            size_t k = 0;
            while (k < pts.size() && pointValue(p, g, pts[k].value, shift, scale) <= v)
                ++k;
            auto take = [&](const vr::TfPoint& a, const vr::TfPoint& b2, double t) {
                r = (qRed(a.color) + (qRed(b2.color) - qRed(a.color)) * t) / 255.0;
                gg = (qGreen(a.color) + (qGreen(b2.color) - qGreen(a.color)) * t) / 255.0;
                b = (qBlue(a.color) + (qBlue(b2.color) - qBlue(a.color)) * t) / 255.0;
                op = a.opacity + (b2.opacity - a.opacity) * t;
            };
            if (k == 0)
                take(pts.front(), pts.front(), 0), op = 0; // abaixo do primeiro ponto: transparente
            else if (k == pts.size())
                take(pts.back(), pts.back(), 0);
            else {
                const double v0 = pointValue(p, g, pts[k - 1].value, shift, scale);
                const double v1 = pointValue(p, g, pts[k].value, shift, scale);
                take(pts[k - 1], pts[k], v1 > v0 ? (v - v0) / (v1 - v0) : 0);
            }
        }
        // opacidade por mm → por passo
        const double a = 1 - std::pow(1 - std::clamp(op, 0.0, 0.999), stepMm);
        lut[size_t(i)] = {float(r), float(gg), float(b), float(a)};
    }
    return lut;
}

bool intersectBox(const Vec3& o, const Vec3& d, const Vec3& lo, const Vec3& hi, double* t0, double* t1)
{
    double tn = -1e18, tf = 1e18;
    const double oa[3] = {o.x, o.y, o.z}, da[3] = {d.x, d.y, d.z};
    const double la[3] = {lo.x, lo.y, lo.z}, ha[3] = {hi.x, hi.y, hi.z};
    for (int i = 0; i < 3; ++i) {
        if (std::abs(da[i]) < 1e-12) {
            if (oa[i] < la[i] || oa[i] > ha[i])
                return false;
            continue;
        }
        double a = (la[i] - oa[i]) / da[i], b = (ha[i] - oa[i]) / da[i];
        if (a > b)
            std::swap(a, b);
        tn = std::max(tn, a);
        tf = std::min(tf, b);
    }
    *t0 = tn;
    *t1 = tf;
    return tf > tn;
}

} // namespace

std::vector<float> vr::transferTable(const Preset& preset, const VolumeGrid& grid, double shift, double stepMm,
                                     double scale)
{
    const auto lut = buildLut(preset, grid, shift, stepMm, scale);
    std::vector<float> out;
    out.reserve(lut.size() * 4);
    for (const LutEntry& e : lut)
        out.insert(out.end(), {e.r, e.g, e.b, e.a});
    return out;
}

void vr::mipWindow(const Preset& preset, const VolumeGrid& grid, double shift, double* lo, double* hi, double scale)
{
    *lo = 0;
    *hi = 1;
    if (preset.points.size() >= 2) {
        *lo = pointValue(preset, grid, preset.points[0].value, shift, scale);
        *hi = pointValue(preset, grid, preset.points[1].value, shift, scale);
        if (*hi <= *lo)
            *hi = *lo + 1;
    }
}

QImage vr::render(const VolumeGrid& grid, const Camera& cam, const Preset& preset, int width, int height,
                  double shift, int downscale)
{
    RenderOptions o;
    o.shift = shift;
    o.downscale = downscale;
    return render(grid, cam, preset, width, height, o);
}

void vr::depthRange(const VolumeGrid& grid, const Camera& cam, double* minDepth, double* maxDepth)
{
    const Vec3 lo = grid.boxMin(), hi = grid.boxMax(), c = grid.center(), d = cam.dir();
    *minDepth = 1e18;
    *maxDepth = -1e18;
    for (int i = 0; i < 8; ++i) {
        const Vec3 p((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
        const double t = (p - c).dot(d);
        *minDepth = std::min(*minDepth, t);
        *maxDepth = std::max(*maxDepth, t);
    }
}

QImage vr::render(const VolumeGrid& grid, const Camera& cam, const Preset& preset, int width, int height,
                  const RenderOptions& opt)
{
    const double shift = opt.shift;
    int downscale = std::max(1, opt.downscale);
    const int w = std::max(1, (width + downscale - 1) / downscale);
    const int h = std::max(1, (height + downscale - 1) / downscale);
    QImage img(w, h, QImage::Format_RGB32);
    img.fill(Qt::black);
    if (grid.data.empty())
        return img;

    const double mmpp = cam.mmPerPixel * double(width) / double(w);
    const Vec3 right = cam.right.normalized(), up = cam.up.normalized(), dir = cam.dir();
    const double stepMm = grid.spacing * (downscale > 1 ? 1.0 : 0.5);
    const double stepVox = stepMm / grid.spacing;
    const std::vector<LutEntry> lut = buildLut(preset, grid, shift, stepMm, opt.widthScale);
    const Vec3 boxLo = grid.boxMin(), boxHi = grid.boxMax(), ext = boxHi - boxLo;
    auto frac = [](double v) { return std::clamp(v, 0.0, 1.0); };
    const Vec3 lo(boxLo.x + ext.x * frac(opt.cropMin.x), boxLo.y + ext.y * frac(opt.cropMin.y),
                  boxLo.z + ext.z * frac(opt.cropMin.z));
    const Vec3 hi(boxLo.x + ext.x * frac(opt.cropMax.x), boxLo.y + ext.y * frac(opt.cropMax.y),
                  boxLo.z + ext.z * frac(opt.cropMax.z));
    const Vec3 volCenter = grid.center();
    const Vec3 light = -dir;      // luz na posição do observador
    const double far = (hi - lo).length() * 2;

    // MIP: janela entre o 1º e o 2º ponto
    double mipLo = 0, mipHi = 1;
    if (preset.mip && preset.points.size() >= 2) {
        mipLo = pointValue(preset, grid, preset.points[0].value, shift, opt.widthScale);
        mipHi = pointValue(preset, grid, preset.points[1].value, shift, opt.widthScale);
        if (mipHi <= mipLo)
            mipHi = mipLo + 1;
    }

    std::vector<int> rows(static_cast<size_t>(h));
    std::iota(rows.begin(), rows.end(), 0);
    QtConcurrent::blockingMap(rows, [&](int py) {
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(py));
        for (int px = 0; px < w; ++px) {
            const Vec3 o = cam.center + right * ((px + 0.5 - w / 2.0) * mmpp) - up * ((py + 0.5 - h / 2.0) * mmpp)
                           - dir * far;
            double t0, t1;
            if (!intersectBox(o, dir, lo, hi, &t0, &t1))
                continue;
            if (opt.clip) { // plano de corte: começa no plano (t em que (p - centro)·dir = clipDepth)
                const double tc = (volCenter - o).dot(dir) + opt.clipDepth;
                t0 = std::max(t0, tc);
                if (t0 >= t1)
                    continue;
            }
            // percorre em coordenadas de voxel (da grade inteira)
            const Vec3 g0 = (o + dir * t0 - boxLo) * (1.0 / grid.spacing);
            const Vec3 gd = dir * stepVox;
            const int steps = int((t1 - t0) / stepMm) + 1;
            if (preset.mip) {
                float best = -1;
                for (int s = 0; s < steps; ++s) {
                    const Vec3 g = g0 + gd * s;
                    best = std::max(best, grid.sampleQ(g.x, g.y, g.z));
                }
                if (best < 0)
                    continue;
                const double v = grid.toValue(best);
                const int gray = int(std::clamp((v - mipLo) / (mipHi - mipLo), 0.0, 1.0) * 255 + 0.5);
                line[px] = qRgb(gray, gray, gray);
                continue;
            }
            float r = 0, gg = 0, b = 0, a = 0;
            for (int s = 0; s < steps && a < 0.98f; ++s) {
                const Vec3 g = g0 + gd * s;
                const float q = grid.sampleQ(g.x, g.y, g.z);
                if (q < 0)
                    continue;
                const LutEntry& e = lut[size_t(std::min(4095, int(q) >> 4))];
                if (e.a < 0.002f)
                    continue;
                float shadeF = 1, spec = 0;
                if (preset.shade) {
                    // gradiente por diferenças centrais no voxel mais próximo
                    const int x = std::clamp(int(g.x + 0.5), 1, grid.nx - 2);
                    const int y = std::clamp(int(g.y + 0.5), 1, grid.ny - 2);
                    const int z = std::clamp(int(g.z + 0.5), 1, grid.nz - 2);
                    auto at = [&grid](int xx, int yy, int zz) {
                        return double(grid.data[(size_t(zz) * grid.ny + yy) * grid.nx + xx]);
                    };
                    const Vec3 grad(at(x + 1, y, z) - at(x - 1, y, z), at(x, y + 1, z) - at(x, y - 1, z),
                                    at(x, y, z + 1) - at(x, y, z - 1));
                    const double len = grad.length();
                    if (len > 1e-3) {
                        const double d = std::abs(grad.dot(light)) / len; // normal = -gradiente
                        shadeF = float(0.25 + 0.75 * d);
                        spec = float(0.25 * std::pow(d, 24));
                    }
                }
                const float w8 = (1 - a) * e.a;
                r += w8 * std::min(1.0f, e.r * shadeF + spec);
                gg += w8 * std::min(1.0f, e.g * shadeF + spec);
                b += w8 * std::min(1.0f, e.b * shadeF + spec);
                a += w8;
            }
            line[px] = qRgb(int(std::min(1.0f, r) * 255 + 0.5f), int(std::min(1.0f, gg) * 255 + 0.5f),
                            int(std::min(1.0f, b) * 255 + 0.5f));
        }
    });
    if (downscale > 1)
        return img.scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return img;
}

GridPtr vr::removeTable(const VolumeGrid& grid)
{
    auto out = std::make_shared<VolumeGrid>(grid);
    const uint16_t air = uint16_t(std::lround(grid.toQ(-1000)));
    const uint16_t thr = uint16_t(std::lround(grid.toQ(-500)));
    const int nx = grid.nx, ny = grid.ny;
    std::vector<int> zs(static_cast<size_t>(grid.nz));
    std::iota(zs.begin(), zs.end(), 0);
    VolumeGrid* g = out.get();
    QtConcurrent::blockingMap(zs, [&](int z) {
        uint16_t* slice = g->data.data() + size_t(z) * nx * ny;
        // rótulos dos componentes conexos (4-vizinhança) acima do limiar
        std::vector<int> label(size_t(nx) * ny, 0);
        std::vector<int> sizes(1, 0);
        std::vector<int> stack;
        for (int i = 0; i < nx * ny; ++i) {
            if (label[size_t(i)] || slice[i] < thr)
                continue;
            const int id = int(sizes.size());
            sizes.push_back(0);
            stack.push_back(i);
            label[size_t(i)] = id;
            while (!stack.empty()) {
                const int p = stack.back();
                stack.pop_back();
                ++sizes[size_t(id)];
                const int x = p % nx, y = p / nx;
                const int nb[4] = {x > 0 ? p - 1 : -1, x < nx - 1 ? p + 1 : -1, y > 0 ? p - nx : -1, y < ny - 1 ? p + nx : -1};
                for (int q : nb)
                    if (q >= 0 && !label[size_t(q)] && slice[q] >= thr) {
                        label[size_t(q)] = id;
                        stack.push_back(q);
                    }
            }
        }
        if (sizes.size() < 2)
            return;
        const int keep = int(std::max_element(sizes.begin() + 1, sizes.end()) - sizes.begin());
        // margem de 2 voxels em volta do corpo (pele, ar junto à superfície)
        std::vector<uint8_t> mask(size_t(nx) * ny, 0);
        for (int i = 0; i < nx * ny; ++i)
            if (label[size_t(i)] == keep) {
                const int x = i % nx, y = i / nx;
                for (int dy = -2; dy <= 2; ++dy)
                    for (int dx = -2; dx <= 2; ++dx) {
                        const int xx = x + dx, yy = y + dy;
                        if (xx >= 0 && yy >= 0 && xx < nx && yy < ny)
                            mask[size_t(yy) * nx + xx] = 1;
                    }
            }
        for (int i = 0; i < nx * ny; ++i)
            if (!mask[size_t(i)])
                slice[i] = std::min(slice[i], air);
    });
    return out;
}
