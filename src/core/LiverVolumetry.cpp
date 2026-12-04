#include "LiverVolumetry.h"
#include "DicomUtils.h"
#include <QLocale>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>

namespace liver {

namespace {

constexpr float kInf = std::numeric_limits<float>::max() / 4;

// Caixa de trabalho (recorte do volume) com grade anisotrópica
struct Box {
    int x0 = 0, y0 = 0, k0 = 0, nx = 0, ny = 0, nk = 0;
    size_t size() const { return size_t(nx) * ny * nk; }
    size_t idx(int x, int y, int k) const { return (size_t(k) * ny + y) * nx + x; }
};

// Transformada de distância euclidiana exata 1D (Felzenszwalb & Huttenlocher) com posições arbitrárias:
// f[i] = custo em i (0 ou infinito, ou distância² parcial), pos[i] = coordenada em mm. Resultado em d.
void edt1d(const float* f, const double* pos, int n, float* d, std::vector<int>& v, std::vector<double>& zb)
{
    v.resize(n);
    zb.resize(n + 1);
    int k = -1;
    for (int q = 0; q < n; ++q) {
        if (f[q] >= kInf)
            continue;
        if (k < 0) {
            k = 0;
            v[0] = q;
            zb[0] = -1e30;
            zb[1] = 1e30;
            continue;
        }
        double s;
        for (;;) {
            const int p = v[k];
            s = ((f[q] + pos[q] * pos[q]) - (f[p] + pos[p] * pos[p])) / (2 * (pos[q] - pos[p]));
            if (s <= zb[k] && k > 0)
                --k;
            else
                break;
        }
        if (s <= zb[k]) {   // k == 0 e a parábola nova domina a única existente
            v[0] = q;
            zb[0] = -1e30;
            zb[1] = 1e30;
            continue;
        }
        ++k;
        v[k] = q;
        zb[k] = s;
        zb[k + 1] = 1e30;
    }
    if (k < 0) {
        std::fill(d, d + n, kInf);
        return;
    }
    int j = 0;
    for (int q = 0; q < n; ++q) {
        while (zb[j + 1] < pos[q])
            ++j;
        const int p = v[j];
        const double dx = pos[q] - pos[p];
        d[q] = float(dx * dx + f[p]);
    }
}

// Distância² (mm²) de cada voxel ao voxel "alvo" mais próximo (alvo = target(i) verdadeiro)
template <typename Pred>
std::vector<float> distanceSquared(const Box& b, double sx, double sy, const std::vector<double>& zpos, Pred target)
{
    std::vector<float> d(b.size());
    for (size_t i = 0; i < d.size(); ++i)
        d[i] = target(i) ? 0.f : kInf;
    std::vector<double> px(b.nx), py(b.ny);
    for (int x = 0; x < b.nx; ++x)
        px[x] = x * sx;
    for (int y = 0; y < b.ny; ++y)
        py[y] = y * sy;
    // eixo x e y por corte (em paralelo), depois z
    std::vector<int> ks(b.nk);
    for (int k = 0; k < b.nk; ++k)
        ks[k] = k;
    QtConcurrent::blockingMap(ks, [&](int k) {
        std::vector<int> v;
        std::vector<double> zb;
        std::vector<float> in(std::max(b.nx, b.ny)), out(std::max(b.nx, b.ny));
        for (int y = 0; y < b.ny; ++y) {
            float* row = &d[b.idx(0, y, k)];
            std::copy(row, row + b.nx, in.begin());
            edt1d(in.data(), px.data(), b.nx, row, v, zb);
        }
        for (int x = 0; x < b.nx; ++x) {
            for (int y = 0; y < b.ny; ++y)
                in[y] = d[b.idx(x, y, k)];
            edt1d(in.data(), py.data(), b.ny, out.data(), v, zb);
            for (int y = 0; y < b.ny; ++y)
                d[b.idx(x, y, k)] = std::min(out[y], kInf);
        }
    });
    std::vector<int> ys(b.ny);
    for (int y = 0; y < b.ny; ++y)
        ys[y] = y;
    QtConcurrent::blockingMap(ys, [&](int y) {
        std::vector<int> v;
        std::vector<double> zb;
        std::vector<float> in(b.nk), out(b.nk);
        for (int x = 0; x < b.nx; ++x) {
            for (int k = 0; k < b.nk; ++k)
                in[k] = d[b.idx(x, y, k)];
            edt1d(in.data(), zpos.data(), b.nk, out.data(), v, zb);
            for (int k = 0; k < b.nk; ++k)
                d[b.idx(x, y, k)] = std::min(out[k], kInf);
        }
    });
    return d;
}

// Componente conexa (vizinhança 6) que contém a semente, dentro de 'in'
std::vector<uint8_t> component(const Box& b, const std::vector<uint8_t>& in, size_t seed)
{
    std::vector<uint8_t> out(b.size(), 0);
    if (!in[seed])
        return out;
    std::vector<size_t> stack{seed};
    out[seed] = 1;
    const size_t sx = 1, sy = size_t(b.nx), sk = size_t(b.nx) * b.ny;
    while (!stack.empty()) {
        const size_t i = stack.back();
        stack.pop_back();
        const int x = int(i % b.nx), y = int((i / b.nx) % b.ny), k = int(i / sk);
        auto push = [&](size_t j) {
            if (in[j] && !out[j]) {
                out[j] = 1;
                stack.push_back(j);
            }
        };
        if (x > 0) push(i - sx);
        if (x + 1 < b.nx) push(i + sx);
        if (y > 0) push(i - sy);
        if (y + 1 < b.ny) push(i + sy);
        if (k > 0) push(i - sk);
        if (k + 1 < b.nk) push(i + sk);
    }
    return out;
}

// Preenche, em cada corte, os buracos cercados pela máscara (vizinhança 4). maxPixels > 0 limita o tamanho do
// buraco preenchido (não fecha cavidades grandes cercadas por músculo, por exemplo).
void fillHoles2D(const Box& b, std::vector<uint8_t>& m, size_t maxPixels = 0)
{
    std::vector<int> ks(b.nk);
    for (int k = 0; k < b.nk; ++k)
        ks[k] = k;
    QtConcurrent::blockingMap(ks, [&](int k) {
        uint8_t* s = &m[b.idx(0, 0, k)];
        const int n = b.nx * b.ny;
        if (std::find(s, s + n, uint8_t(1)) == s + n)
            return;
        std::vector<uint8_t> seen(n, 0);
        std::vector<int> region, stack;
        for (int start = 0; start < n; ++start) {
            if (s[start] || seen[start])
                continue;
            region.clear();
            stack.assign(1, start);
            seen[start] = 1;
            bool border = false;
            while (!stack.empty()) {
                const int i = stack.back();
                stack.pop_back();
                region.push_back(i);
                const int x = i % b.nx, y = i / b.nx;
                if (x == 0 || y == 0 || x == b.nx - 1 || y == b.ny - 1)
                    border = true;
                auto push = [&](int j) {
                    if (!s[j] && !seen[j]) {
                        seen[j] = 1;
                        stack.push_back(j);
                    }
                };
                if (x > 0) push(i - 1);
                if (x + 1 < b.nx) push(i + 1);
                if (y > 0) push(i - b.nx);
                if (y + 1 < b.ny) push(i + b.nx);
            }
            if (!border && (maxPixels == 0 || region.size() <= maxPixels))
                for (int i : region)
                    s[i] = 1;
        }
    });
}

// Corte e pixel (contínuos) de um ponto do paciente
bool locate(const Volume& vol, const Vec3& p, int* k, double* x, double* y)
{
    if (vol.slices.empty())
        return false;
    const double t = (p - vol.origins.front()).dot(vol.normal);
    int best = 0;
    for (size_t i = 1; i < vol.z.size(); ++i)
        if (std::abs(vol.z[i] - t) < std::abs(vol.z[best] - t))
            best = int(i);
    if (std::abs(vol.z[best] - t) > std::max(vol.sliceGap, 1e-3) * 0.75)
        return false;
    const Vec3 d = p - vol.origins[best];
    *k = best;
    *x = d.dot(vol.row) / vol.sx;
    *y = d.dot(vol.col) / vol.sy;
    return *x >= -0.5 && *y >= -0.5 && *x < vol.nx - 0.5 && *y < vol.ny - 0.5;
}

} // namespace

double Segmentation::sliceThickness(int k) const
{
    const auto& z = vol->z;
    if (z.size() < 2)
        return vol->slices.empty() ? 1 : std::max(0.1, vol->slices[0]->sliceThickness);
    if (k == 0)
        return z[1] - z[0];
    if (k + 1 == int(z.size()))
        return z[k] - z[k - 1];
    return (z[k + 1] - z[k - 1]) / 2;
}

double Segmentation::volumeMl() const
{
    double mm3 = 0;
    for (size_t k = 0; k < mask.size(); ++k) {
        const size_t n = size_t(std::count(mask[k].begin(), mask[k].end(), uint8_t(1)));
        mm3 += n * vol->sx * vol->sy * sliceThickness(int(k));
    }
    return mm3 / 1000;
}

double Segmentation::meanValue() const
{
    double sum = 0, n = 0;
    for (size_t k = 0; k < mask.size(); ++k) {
        const auto& px = vol->slices[k]->pixels;
        for (size_t i = 0; i < mask[k].size(); ++i)
            if (mask[k][i] && std::isfinite(px[i])) {
                sum += px[i];
                ++n;
            }
    }
    return n > 0 ? sum / n : 0;
}

int Segmentation::firstSlice() const
{
    for (size_t k = 0; k < mask.size(); ++k)
        if (std::find(mask[k].begin(), mask[k].end(), uint8_t(1)) != mask[k].end())
            return int(k);
    return -1;
}

int Segmentation::lastSlice() const
{
    for (int k = int(mask.size()) - 1; k >= 0; --k)
        if (std::find(mask[k].begin(), mask[k].end(), uint8_t(1)) != mask[k].end())
            return k;
    return -1;
}

double Segmentation::heightMm() const
{
    const int a = firstSlice(), b = lastSlice();
    if (a < 0)
        return 0;
    return vol->z[b] - vol->z[a] + (sliceThickness(a) + sliceThickness(b)) / 2;
}

int Segmentation::sliceFor(const LoadedImage& img) const
{
    for (size_t k = 0; k < vol->slices.size(); ++k)
        if (vol->slices[k].get() == &img)
            return int(k);
    if (!img.hasPosition || img.width != vol->nx || img.height != vol->ny)
        return -1;
    if (img.hasOrientation && std::abs(img.rowDir.cross(img.colDir).normalized().dot(vol->normal)) < 0.999)
        return -1;
    int k;
    double x, y;
    if (!locate(*vol, img.position, &k, &x, &y))
        return -1;
    return std::abs(x) < 0.5 && std::abs(y) < 0.5 ? k : -1;
}

Vec3 Segmentation::world(int k, double x, double y) const
{
    return vol->origins[k] + vol->row * (x * vol->sx) + vol->col * (y * vol->sy);
}

bool suggestRange(const Volume& vol, const Vec3& seed, double* lo, double* hi, double* mean)
{
    int k;
    double fx, fy;
    if (!locate(vol, seed, &k, &fx, &fy))
        return false;
    const int cx = int(std::lround(fx)), cy = int(std::lround(fy));
    // vizinhança de ~10 mm no plano e ±1 corte
    const int rx = std::max(2, int(std::lround(10 / vol.sx))), ry = std::max(2, int(std::lround(10 / vol.sy)));
    std::vector<float> v;
    for (int kk = std::max(0, k - 1); kk <= std::min(int(vol.slices.size()) - 1, k + 1); ++kk) {
        const auto& s = *vol.slices[kk];
        for (int y = cy - ry; y <= cy + ry; ++y)
            for (int x = cx - rx; x <= cx + rx; ++x) {
                const double dx = (x - cx) * vol.sx, dy = (y - cy) * vol.sy;
                if (s.contains(x, y) && dx * dx + dy * dy <= 100 && std::isfinite(s.valueAt(x, y)))
                    v.push_back(s.valueAt(x, y));
            }
    }
    if (v.size() < 5)
        return false;
    // robusto: mediana e desvio pelo intervalo interquartil (ignora vasos e bordas)
    std::sort(v.begin(), v.end());
    const double med = v[v.size() / 2];
    const double iqr = v[v.size() * 3 / 4] - v[v.size() / 4];
    const double sd = iqr / 1.349;
    const double half = std::clamp(2.5 * sd, 45.0, 100.0);
    *lo = med - half;
    *hi = med + half;
    if (mean)
        *mean = med;
    return true;
}

SegPtr segment(const VolumePtr& vol, const Params& p, QString* error, std::atomic<int>* progress)
{
    auto fail = [error](const QString& msg) -> SegPtr {
        if (error)
            *error = msg;
        return nullptr;
    };
    auto step = [progress](int v) {
        if (progress)
            *progress = v;
    };
    if (!vol || vol->slices.size() < 3)
        return fail(QStringLiteral("A volumetria precisa de uma série volumétrica (TC com vários cortes)."));
    int sk;
    double fx, fy;
    if (!locate(*vol, p.seed, &sk, &fx, &fy))
        return fail(QStringLiteral("O ponto inicial está fora da série."));
    const int nk = int(vol->slices.size());
    const int k0 = p.firstSlice >= 0 ? std::clamp(p.firstSlice, 0, nk - 1) : 0;
    const int k1 = p.lastSlice >= 0 ? std::clamp(p.lastSlice, k0, nk - 1) : nk - 1;
    if (sk < k0 || sk > k1)
        return fail(QStringLiteral("O ponto inicial está fora dos limites de cortes escolhidos."));
    const int sx = int(std::lround(fx)), sy = int(std::lround(fy));
    const float seedValue = vol->slices[sk]->valueAt(sx, sy);
    if (!(seedValue >= p.lo && seedValue <= p.hi))
        return fail(QStringLiteral("A densidade no ponto inicial (%1 HU) está fora da faixa escolhida.")
                        .arg(QLocale(QLocale::Portuguese, QLocale::Brazil).toString(seedValue, 'f', 0)));
    step(5);

    // 1) limiar no volume inteiro e componente conexa da semente (define a caixa de trabalho)
    Box full{0, 0, k0, vol->nx, vol->ny, k1 - k0 + 1};
    std::vector<uint8_t> thr(full.size());
    for (int k = 0; k < full.nk; ++k) {
        const auto& px = vol->slices[k0 + k]->pixels;
        uint8_t* o = &thr[full.idx(0, 0, k)];
        const size_t n = size_t(full.nx) * full.ny;
        for (size_t i = 0; i < n && i < px.size(); ++i)
            o[i] = px[i] >= p.lo && px[i] <= p.hi;
    }
    const auto comp0 = component(full, thr, full.idx(sx, sy, sk - k0));
    step(20);

    // caixa delimitadora + margem
    int bx0 = full.nx, by0 = full.ny, bk0 = full.nk, bx1 = -1, by1 = -1, bk1 = -1;
    for (int k = 0; k < full.nk; ++k)
        for (int y = 0; y < full.ny; ++y) {
            const uint8_t* r = &comp0[full.idx(0, y, k)];
            for (int x = 0; x < full.nx; ++x)
                if (r[x]) {
                    bx0 = std::min(bx0, x); bx1 = std::max(bx1, x);
                    by0 = std::min(by0, y); by1 = std::max(by1, y);
                    bk0 = std::min(bk0, k); bk1 = std::max(bk1, k);
                }
        }
    const int m = 2;
    Box b;
    b.x0 = std::max(0, bx0 - m);
    b.y0 = std::max(0, by0 - m);
    b.k0 = std::max(0, bk0 - 1);
    b.nx = std::min(full.nx - 1, bx1 + m) - b.x0 + 1;
    b.ny = std::min(full.ny - 1, by1 + m) - b.y0 + 1;
    b.nk = std::min(full.nk - 1, bk1 + 1) - b.k0 + 1;
    std::vector<uint8_t> t(b.size());
    for (int k = 0; k < b.nk; ++k)
        for (int y = 0; y < b.ny; ++y)
            for (int x = 0; x < b.nx; ++x)
                t[b.idx(x, y, k)] = comp0[full.idx(b.x0 + x, b.y0 + y, b.k0 + k)];
    std::vector<uint8_t>().swap(thr);
    const size_t seedIdx = b.idx(sx - b.x0, sy - b.y0, sk - k0 - b.k0);
    std::vector<double> zpos(b.nk);
    for (int k = 0; k < b.nk; ++k)
        zpos[k] = vol->z[k0 + b.k0 + k];

    // vasos e pequenas lesões (até ~20 cm² por corte) entram antes da separação, para a abertura não cortar o
    // parênquima fino entre um vaso calibroso e a cápsula
    if (p.fillVessels)
        fillHoles2D(b, t, size_t(2000 / (vol->sx * vol->sy)));
    std::vector<uint8_t> liverMask = t;
    // 2) abertura por reconstrução: erosão (distância à borda > r), componente da semente, dilatação condicional
    if (p.separationMm > 0) {
        const double r = p.separationMm;
        const float r2 = float(r * r);
        auto dIn = distanceSquared(b, vol->sx, vol->sy, zpos, [&](size_t i) { return !t[i]; });
        step(45);
        std::vector<uint8_t> eroded(b.size());
        for (size_t i = 0; i < eroded.size(); ++i)
            eroded[i] = dIn[i] > r2;
        // a semente pode cair perto da borda: usa o voxel erodido mais próximo dela no mesmo corte
        size_t start = seedIdx;
        if (!eroded[start]) {
            const int ks = int(seedIdx / (size_t(b.nx) * b.ny));
            const int xs = int(seedIdx % b.nx), ys = int((seedIdx / b.nx) % b.ny);
            double best = 1e30;
            const int rad = int(std::ceil(3 * r / std::min(vol->sx, vol->sy)));
            for (int y = std::max(0, ys - rad); y <= std::min(b.ny - 1, ys + rad); ++y)
                for (int x = std::max(0, xs - rad); x <= std::min(b.nx - 1, xs + rad); ++x) {
                    const size_t j = b.idx(x, y, ks);
                    const double dx = (x - xs) * vol->sx, dy = (y - ys) * vol->sy, d = dx * dx + dy * dy;
                    if (eroded[j] && d < best) {
                        best = d;
                        start = j;
                    }
                }
        }
        if (eroded[start]) {
            const auto core = component(b, eroded, start);
            std::vector<uint8_t>().swap(eroded);
            std::vector<float>().swap(dIn);
            step(60);
            auto dOut = distanceSquared(b, vol->sx, vol->sy, zpos, [&](size_t i) { return core[i] != 0; });
            // margem de um voxel para compensar a discretização da esfera
            const double rr = r + 0.5 * std::max(vol->sx, vol->sy);
            const float rr2 = float(rr * rr);
            std::vector<uint8_t> grown(b.size());
            for (size_t i = 0; i < grown.size(); ++i)
                grown[i] = t[i] && dOut[i] <= rr2;
            liverMask = component(b, grown, seedIdx);
            if (!liverMask[seedIdx])
                liverMask = component(b, grown, start);
        }
        // se nada sobrevive à erosão (órgão menor que a separação), fica a componente conexa simples
    }
    step(80);

    // 3) vasos e pequenas lesões internas
    if (p.fillVessels)
        fillHoles2D(b, liverMask);
    step(90);

    auto seg = std::make_shared<Segmentation>();
    seg->vol = vol;
    seg->params = p;
    seg->mask.assign(vol->slices.size(), {});
    for (size_t k = 0; k < vol->slices.size(); ++k)
        seg->mask[k].assign(size_t(vol->nx) * vol->ny, 0);
    for (int k = 0; k < b.nk; ++k) {
        auto& dst = seg->mask[k0 + b.k0 + k];
        for (int y = 0; y < b.ny; ++y)
            for (int x = 0; x < b.nx; ++x)
                if (liverMask[b.idx(x, y, k)])
                    dst[size_t(b.y0 + y) * vol->nx + b.x0 + x] = 1;
    }
    step(100);
    return seg;
}

int paint(Segmentation& seg, int k, const QPointF& c, double radiusMm, bool add)
{
    if (k < 0 || k >= int(seg.mask.size()))
        return 0;
    const auto& vol = *seg.vol;
    auto& m = seg.mask[k];
    const auto& px = vol.slices[k]->pixels;
    const int rx = int(std::ceil(radiusMm / vol.sx)), ry = int(std::ceil(radiusMm / vol.sy));
    int changed = 0;
    for (int y = int(c.y()) - ry; y <= int(c.y()) + ry; ++y)
        for (int x = int(c.x()) - rx; x <= int(c.x()) + rx; ++x) {
            if (x < 0 || y < 0 || x >= vol.nx || y >= vol.ny)
                continue;
            const double dx = (x + 0.5 - c.x()) * vol.sx, dy = (y + 0.5 - c.y()) * vol.sy;
            if (dx * dx + dy * dy > radiusMm * radiusMm)
                continue;
            const size_t i = size_t(y) * vol.nx + x;
            // fora do corpo (ar) o pincel de inclusão não pinta
            const uint8_t v = add ? uint8_t(std::isfinite(px[i]) && px[i] > -300) : 0;
            if (m[i] != v && (add ? v == 1 : true)) {
                m[i] = v;
                ++changed;
            }
        }
    if (changed)
        ++seg.version;
    return changed;
}

std::pair<int, int> sliceRange(const Segmentation& seg, int k, double aboveMm, double belowMm)
{
    const auto& vol = *seg.vol;
    const int n = int(seg.mask.size());
    if (k < 0 || k >= n || int(vol.z.size()) != n)
        return {k, k};
    // z cresce na direção da normal; a cabeça é o lado de +z do paciente
    const double head = vol.normal.z >= 0 ? 1.0 : -1.0;
    int first = k, last = k;
    for (int j = 0; j < n; ++j) {
        const double d = (vol.z[size_t(j)] - vol.z[size_t(k)]) * head;   // > 0 = acima
        const bool in = d >= 0 ? d <= aboveMm + 1e-6 : -d <= belowMm + 1e-6;
        if (in) {
            first = std::min(first, j);
            last = std::max(last, j);
        }
    }
    return {first, last};
}

int paintRange(Segmentation& seg, int k, const QPointF& c, double radiusMm, bool add, double aboveMm, double belowMm)
{
    const auto [a, b] = sliceRange(seg, k, aboveMm, belowMm);
    int changed = 0;
    for (int j = a; j <= b; ++j)
        changed += paint(seg, j, c, radiusMm, add);
    return changed;
}

Split splitByPlane(const Segmentation& seg, const Vec3& point, const Vec3& normal)
{
    Split s;
    const auto& vol = *seg.vol;
    const Vec3 n = normal.normalized();
    for (size_t k = 0; k < seg.mask.size(); ++k) {
        const double voxel = vol.sx * vol.sy * seg.sliceThickness(int(k)) / 1000;
        // distância ao plano é linear em x e y: d = d0 + x·a + y·b
        const double d0 = (vol.origins[k] - point).dot(n);
        const double a = vol.row.dot(n) * vol.sx, bb = vol.col.dot(n) * vol.sy;
        for (int y = 0; y < vol.ny; ++y) {
            const uint8_t* r = &seg.mask[k][size_t(y) * vol.nx];
            for (int x = 0; x < vol.nx; ++x)
                if (r[x])
                    (d0 + a * x + bb * y >= 0 ? s.volumeA : s.volumeB) += voxel;
        }
    }
    return s;
}

std::vector<uint8_t> labelsForImage(const Segmentation& seg, const LoadedImage& img, const Plane& plane)
{
    std::vector<uint8_t> out;
    const auto& vol = *seg.vol;
    if (!img.hasPosition || !img.hasOrientation || img.width <= 0 || vol.z.empty())
        return out;
    out.assign(size_t(img.width) * img.height, 0);
    const int k = seg.sliceFor(img);
    const Vec3 n = plane.normal.normalized();
    if (k >= 0) {   // corte original: cópia direta
        const auto& m = seg.mask[k];
        for (int y = 0; y < img.height; ++y)
            for (int x = 0; x < img.width; ++x) {
                const size_t i = size_t(y) * img.width + x;
                if (!m[i])
                    continue;
                out[i] = plane.valid && (seg.world(k, x, y) - plane.point).dot(n) < 0 ? 2 : 1;
            }
        return out;
    }
    const double half = std::max(vol.sliceGap, 1e-3) * 0.5;
    const Vec3 o0 = vol.origins.front();
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) {
            const Vec3 p = img.position + img.rowDir * (x * img.spacingX) + img.colDir * (y * img.spacingY);
            const double t = (p - o0).dot(vol.normal);
            if (t < vol.z.front() - half || t > vol.z.back() + half)
                continue;
            auto it = std::lower_bound(vol.z.begin(), vol.z.end(), t);
            int kk = int(it - vol.z.begin());
            if (kk == int(vol.z.size()) || (kk > 0 && t - vol.z[kk - 1] < vol.z[kk] - t))
                --kk;
            const Vec3 d = p - vol.origins[kk];
            const int px = int(std::lround(d.dot(vol.row) / vol.sx)), py = int(std::lround(d.dot(vol.col) / vol.sy));
            if (px < 0 || py < 0 || px >= vol.nx || py >= vol.ny || !seg.mask[kk][size_t(py) * vol.nx + px])
                continue;
            out[size_t(y) * img.width + x] = plane.valid && (p - plane.point).dot(n) < 0 ? 2 : 1;
        }
    return out;
}

QString sideName(const Vec3& normal)
{
    const Vec3 n = normal.normalized();
    const double ax = std::abs(n.x), ay = std::abs(n.y), az = std::abs(n.z);
    if (ax >= ay && ax >= az)
        return n.x > 0 ? QStringLiteral("esquerdo") : QStringLiteral("direito");
    if (ay >= az)
        return n.y > 0 ? QStringLiteral("posterior") : QStringLiteral("anterior");
    return n.z > 0 ? QStringLiteral("cranial") : QStringLiteral("caudal");
}

double areaMm2(const Segmentation& seg, int k)
{
    if (k < 0 || k >= int(seg.mask.size()))
        return 0;
    return double(std::count(seg.mask[k].begin(), seg.mask[k].end(), uint8_t(1))) * seg.vol->sx * seg.vol->sy;
}

std::vector<int> keySlices(const Segmentation& seg, double spacingMm)
{
    std::vector<int> keys;
    const int a = seg.firstSlice(), b = seg.lastSlice();
    if (a < 0 || spacingMm <= 0)
        return keys;
    const auto& z = seg.vol->z;
    // posições regulares centradas na extensão do fígado (amostragem sistemática de Cavalieri)
    const double extent = z[b] - z[a];
    const int n = int(std::floor(extent / spacingMm)) + 1;
    const double start = z[a] + (extent - (n - 1) * spacingMm) / 2;
    for (int i = 0; i < n; ++i) {
        const double target = start + i * spacingMm;
        int best = a;
        for (int k = a; k <= b; ++k)
            if (std::abs(z[k] - target) < std::abs(z[best] - target))
                best = k;
        if (keys.empty() || keys.back() != best)
            keys.push_back(best);
    }
    return keys;
}

namespace {
// Distância com sinal (mm) de um corte: negativa dentro da máscara, positiva fora
std::vector<float> signedDistance(const Segmentation& seg, int k)
{
    const auto& vol = *seg.vol;
    Box b{0, 0, 0, vol.nx, vol.ny, 1};
    const std::vector<double> z{0};
    const auto& m = seg.mask[k];
    const auto out = distanceSquared(b, vol.sx, vol.sy, z, [&](size_t i) { return m[i] != 0; });   // até o fígado
    const auto in = distanceSquared(b, vol.sx, vol.sy, z, [&](size_t i) { return m[i] == 0; });   // até o fundo
    std::vector<float> d(m.size());
    for (size_t i = 0; i < d.size(); ++i)
        d[i] = m[i] ? -std::sqrt(std::min(in[i], 1e12f)) : std::sqrt(std::min(out[i], 1e12f));
    return d;
}
} // namespace

void interpolateBetweenKeys(Segmentation& seg, const std::vector<int>& keys, int fromKey, int toKey)
{
    if (keys.size() < 2)
        return;
    if (toKey < 0 || toKey >= int(keys.size()))
        toKey = int(keys.size()) - 1;
    const int p0 = std::max(0, fromKey - 1), p1 = std::min(int(keys.size()) - 2, toKey);
    const auto& z = seg.vol->z;
    for (int p = p0; p <= p1; ++p) {
        const int ka = keys[p], kb = keys[p + 1];
        if (kb - ka < 2)
            continue;
        const auto da = signedDistance(seg, ka), db = signedDistance(seg, kb);
        for (int k = ka + 1; k < kb; ++k) {
            const float t = float((z[k] - z[ka]) / std::max(1e-6, z[kb] - z[ka]));
            auto& m = seg.mask[k];
            for (size_t i = 0; i < m.size(); ++i)
                m[i] = (1 - t) * da[i] + t * db[i] <= 0 ? 1 : 0;
        }
    }
    ++seg.version;
}

double cavalieriMl(const Segmentation& seg, const std::vector<int>& keys, double spacingMm)
{
    double sum = 0;
    for (int k : keys)
        sum += areaMm2(seg, k);
    return sum * spacingMm / 1000;
}

double bodySurfaceArea(double weightKg, double heightCm)
{
    if (weightKg <= 0 || heightCm <= 0)
        return 0;
    return std::sqrt(weightKg * heightCm / 3600.0);
}

double standardLiverVolume(double bsa)
{
    return bsa > 0 ? -794.41 + 1267.28 * bsa : 0;
}

void readBody(const QString& path, double* weightKg, double* heightCm)
{
    *weightKg = 0;
    *heightCm = 0;
    DcmFileFormat ff;
    if (ff.loadFile(dicomutil::toOFFilename(path), EXS_Unknown, EGL_noChange, 4096).bad())
        return;
    Float64 w = 0, h = 0;
    if (ff.getDataset()->findAndGetFloat64(DCM_PatientWeight, w).good() && w > 0)
        *weightKg = w;
    if (ff.getDataset()->findAndGetFloat64(DCM_PatientSize, h).good() && h > 0)
        *heightCm = h < 3 ? h * 100 : h;   // padrão: metros
}

} // namespace liver
