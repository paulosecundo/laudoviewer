#include "HeadAlign.h"
#include "Mpr.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace headalign {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr float kOutside = -1000.f;

double rad(double deg) { return deg * kPi / 180; }

// Grade isotrópica com os valores amostrados do volume
struct Grid {
    int nx = 0, ny = 0, nz = 0;
    double step = 2;
    Vec3 origin;
    std::vector<float> v;

    float at(int x, int y, int z) const { return v[(size_t(z) * ny + y) * nx + x]; }
    Vec3 pos(int x, int y, int z) const { return origin + Vec3(x * step, y * step, z * step); }
    float sample(const Vec3& p) const
    {
        const double fx = (p.x - origin.x) / step, fy = (p.y - origin.y) / step, fz = (p.z - origin.z) / step;
        if (fx < 0 || fy < 0 || fz < 0 || fx > nx - 1.001 || fy > ny - 1.001 || fz > nz - 1.001)
            return kOutside;
        const int x = int(fx), y = int(fy), z = int(fz);
        const float ax = float(fx - x), ay = float(fy - y), az = float(fz - z);
        auto l = [](float a, float b, float t) { return a + (b - a) * t; };
        const float c00 = l(at(x, y, z), at(x + 1, y, z), ax), c10 = l(at(x, y + 1, z), at(x + 1, y + 1, z), ax);
        const float c01 = l(at(x, y, z + 1), at(x + 1, y, z + 1), ax), c11 = l(at(x, y + 1, z + 1), at(x + 1, y + 1, z + 1), ax);
        return l(l(c00, c10, ay), l(c01, c11, ay), az);
    }
};

float feature(float v)
{
    return std::clamp(v, -200.f, 1200.f);
}

Vec3 normalFor(double yawDeg, double rollDeg)
{
    const double y = rad(yawDeg), r = rad(rollDeg);
    return Vec3(std::cos(r) * std::cos(y), std::cos(r) * std::sin(y), -std::sin(r));
}

struct Sym {
    const Grid& g;
    const std::vector<Vec3>& pts;
    const std::vector<float>& vals;
    Vec3 c0;
    double cost(double yaw, double roll, double d, int stride) const
    {
        const Vec3 n = normalFor(yaw, roll);
        double sum = 0;
        int count = 0;
        for (size_t i = 0; i < pts.size(); i += size_t(stride)) {
            const Vec3& p = pts[i];
            const double s = (p - c0).dot(n) - d;
            const Vec3 q = p - n * (2 * s);
            sum += std::abs(vals[i] - feature(g.sample(q)));
            ++count;
        }
        return count ? sum / count : 1e9;
    }
};

} // namespace

Result align(const Sampler& sample, const Vec3& lo, const Vec3& hi, std::atomic<int>* progress)
{
    Result r;
    auto prog = [&](int v) {
        if (progress)
            progress->store(v);
    };
    // 1) grade de ~2 mm (no máximo 140 pontos por eixo)
    Grid g;
    const Vec3 ext = hi - lo;
    g.step = std::max({2.0, ext.x / 139, ext.y / 139, ext.z / 139});
    g.nx = std::max(2, int(ext.x / g.step) + 1);
    g.ny = std::max(2, int(ext.y / g.step) + 1);
    g.nz = std::max(2, int(ext.z / g.step) + 1);
    if (g.nz < 10) {
        r.error = QStringLiteral("Poucos cortes: é preciso uma série volumétrica do crânio.");
        return r;
    }
    g.origin = lo;
    g.v.resize(size_t(g.nx) * g.ny * g.nz);
    for (int z = 0; z < g.nz; ++z) {
        for (int y = 0; y < g.ny; ++y)
            for (int x = 0; x < g.nx; ++x) {
                bool in = false;
                const float v = sample(g.pos(x, y, z), &in);
                g.v[(size_t(z) * g.ny + y) * g.nx + x] = in ? v : kOutside;
            }
        prog(5 + 35 * z / g.nz);
    }

    // 2) pontos da cabeça (partes moles e osso) e centro
    std::vector<Vec3> pts;
    std::vector<float> vals;
    Vec3 c0;
    double nHead = 0;
    int nBone = 0;
    for (int z = 0; z < g.nz; ++z)
        for (int y = 0; y < g.ny; ++y)
            for (int x = 0; x < g.nx; ++x) {
                const float v = g.at(x, y, z);
                if (v > -300) {
                    c0 = c0 + g.pos(x, y, z);
                    ++nHead;
                }
                nBone += v > 250;
            }
    if (nHead < 1000 || nBone < 200) {
        r.error = QStringLiteral("Não encontrei o crânio: use uma série de TC do crânio (com osso e partes moles).");
        return r;
    }
    c0 = c0 * (1.0 / nHead);
    const int stride = std::max(1, int(nHead / 30000));
    int k = 0;
    for (int z = 0; z < g.nz; ++z)
        for (int y = 0; y < g.ny; ++y)
            for (int x = 0; x < g.nx; ++x) {
                const float v = g.at(x, y, z);
                if (v > -300 && (k++ % stride) == 0) {
                    pts.push_back(g.pos(x, y, z));
                    vals.push_back(feature(v));
                }
            }
    prog(45);

    // 3) plano de simetria: grade grosseira e depois busca local
    const Sym sym{g, pts, vals, c0};
    const int coarse = std::max(1, int(pts.size() / 6000));
    double best = 1e18, by = 0, br = 0, bd = 0;
    for (double yaw = -24; yaw <= 24.01; yaw += 4)
        for (double roll = -24; roll <= 24.01; roll += 4)
            for (double d = -12; d <= 12.01; d += 3) {
                const double c = sym.cost(yaw, roll, d, coarse);
                if (c < best)
                    best = c, by = yaw, br = roll, bd = d;
            }
    prog(70);
    best = sym.cost(by, br, bd, 1);
    for (double sa = 2, sd = 1.5; sa >= 0.2; sa /= 2, sd /= 2) {
        bool moved = true;
        for (int it = 0; moved && it < 30; ++it) {
            moved = false;
            const std::array<std::array<double, 3>, 6> deltas = {{{sa, 0, 0}, {-sa, 0, 0}, {0, sa, 0}, {0, -sa, 0}, {0, 0, sd}, {0, 0, -sd}}};
            for (const auto& dl : deltas) {
                const double c = sym.cost(by + dl[0], br + dl[1], bd + dl[2], 1);
                if (c < best - 1e-9) {
                    best = c, by += dl[0], br += dl[1], bd += dl[2];
                    moved = true;
                }
            }
        }
    }
    prog(85);
    Vec3 n = normalFor(by, br);
    const Vec3 center = c0 + n * bd;
    // simetria relativa: custo do plano contra o custo de comparar com o fundo
    double spread = 0;
    for (float v : vals)
        spread += std::abs(v - feature(kOutside));
    spread /= std::max<size_t>(1, vals.size());
    r.symmetry = std::clamp(1 - best / std::max(1.0, spread), 0.0, 1.0);

    // 4) eixo anteroposterior: eixo maior do conteúdo intracraniano (entre ossos nos dois sentidos) no plano médio
    Vec3 zp = Vec3(0, 0, 1) - n * n.z;
    zp = zp.normalized();
    const Vec3 yp = zp.cross(n).normalized();   // posterior
    double sss = 0, stt = 0, sst = 0, ms = 0, mt = 0;
    int cnt = 0;
    std::vector<std::array<double, 2>> st;
    for (int z = 0; z < g.nz; ++z)
        for (int y = 0; y < g.ny; ++y) {
            int x0 = -1, x1 = -1;
            for (int x = 0; x < g.nx; ++x)
                if (g.at(x, y, z) > 250) {
                    if (x0 < 0)
                        x0 = x;
                    x1 = x;
                }
            if (x1 - x0 < 4)
                continue;
            for (int x = x0 + 1; x < x1; ++x) {
                const float v = g.at(x, y, z);
                if (v < 0 || v > 80)
                    continue;
                // osso também à frente e atrás
                bool front = false, back = false;
                for (int yy = y - 1; yy >= 0 && !front; --yy)
                    front = g.at(x, yy, z) > 250;
                for (int yy = y + 1; yy < g.ny && !back; ++yy)
                    back = g.at(x, yy, z) > 250;
                if (!front || !back)
                    continue;
                const Vec3 d = g.pos(x, y, z) - center;
                st.push_back({d.dot(yp), d.dot(zp)});
            }
        }
    double pitch = 0;
    if (st.size() > 200) {
        for (const auto& p : st)
            ms += p[0], mt += p[1];
        cnt = int(st.size());
        ms /= cnt;
        mt /= cnt;
        for (const auto& p : st) {
            const double a = p[0] - ms, b = p[1] - mt;
            sss += a * a, stt += b * b, sst += a * b;
        }
        // ângulo do eixo maior em relação ao eixo posterior (no plano yp–zp)
        double theta = 0.5 * std::atan2(2 * sst, sss - stt);
        if (std::abs(theta) > kPi / 4)   // o eixo maior deveria ser anteroposterior
            theta = 0;
        pitch = std::clamp(theta * 180 / kPi, -30.0, 30.0);
    }
    const Vec3 post = mpr::rotate(yp, n, rad(pitch)).normalized();
    // superior = esquerda × posterior
    Vec3 sup = n.cross(post).normalized();
    if (sup.z < 0) {   // não deveria acontecer; garante a orientação
        sup = sup * -1;
    }
    r.ok = true;
    r.center = center;
    r.left = n;
    r.posterior = post;
    r.superior = sup;
    r.yawDeg = by;
    r.rollDeg = br;
    r.pitchDeg = pitch;
    prog(100);
    return r;
}

Result align(const Volume& vol, std::atomic<int>* progress)
{
    Vec3 cs[8];
    vol.corners(cs);
    Vec3 lo = cs[0], hi = cs[0];
    for (const Vec3& p : cs) {
        lo = Vec3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
        hi = Vec3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
    }
    return align([&vol](const Vec3& p, bool* in) { return vol.sample(p, in); }, lo, hi, progress);
}

} // namespace headalign
