#include "ProfileAlign.h"

#include <algorithm>
#include <cmath>
#include <numeric>

#include "ImageCache.h"

namespace align {

namespace {

// Reamostra (pos, val) numa grade de 1 mm a partir de start
std::vector<double> resample(const std::vector<double>& pos, const std::vector<double>& val, double start, int n)
{
    std::vector<double> out(size_t(n), 0.0);
    size_t k = 0;
    for (int i = 0; i < n; ++i) {
        const double z = start + i;
        while (k + 1 < pos.size() && pos[k + 1] < z)
            ++k;
        if (k + 1 >= pos.size()) {
            out[size_t(i)] = val.back();
            continue;
        }
        const double span = pos[k + 1] - pos[k];
        const double t = span > 0 ? std::clamp((z - pos[k]) / span, 0.0, 1.0) : 0.0;
        out[size_t(i)] = val[k] + (val[k + 1] - val[k]) * t;
    }
    return out;
}

double ncc(const double* a, const double* b, int n)
{
    if (n < 3)
        return 0;
    const double ma = std::accumulate(a, a + n, 0.0) / n, mb = std::accumulate(b, b + n, 0.0) / n;
    double sab = 0, saa = 0, sbb = 0;
    for (int i = 0; i < n; ++i) {
        sab += (a[i] - ma) * (b[i] - mb);
        saa += (a[i] - ma) * (a[i] - ma);
        sbb += (b[i] - mb) * (b[i] - mb);
    }
    return saa > 1e-12 && sbb > 1e-12 ? sab / std::sqrt(saa * sbb) : 0;
}

} // namespace

Profile seriesProfile(const SeriesInfo& series, const Vec3& normal, int maxSlices)
{
    Profile p;
    struct Item { double pos; const ImageRef* ref; };
    std::vector<Item> items;
    for (const ImageRef& r : series.images)
        if (r.hasPosition)
            items.push_back({r.position.dot(normal), &r});
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.pos < b.pos; });
    if (items.size() < 5)
        return p;
    const size_t step = std::max<size_t>(1, items.size() / size_t(std::max(5, maxSlices)));
    const bool ct = series.modality == QLatin1String("CT");
    for (size_t i = 0; i < items.size(); i += step) {
        const ImagePtr img = ImageCache::instance().get(*items[i].ref);
        if (!img || img->isColor || img->pixels.empty())
            continue;
        double bodyThr = -500, boneThr = 250;
        if (!ct) {   // RM e outras: limiar relativo ao máximo do corte
            const float mx = *std::max_element(img->pixels.begin(), img->pixels.end());
            bodyThr = 0.12 * mx;
        }
        long total = 0, body = 0, bone = 0;
        for (int y = 0; y < img->height; y += 2)
            for (int x = 0; x < img->width; x += 2) {
                const float v = img->valueAt(x, y);
                ++total;
                if (v > bodyThr)
                    ++body;
                if (ct && v > boneThr)
                    ++bone;
            }
        if (total == 0)
            continue;
        // fração física (independente do campo de visão): área em mm², normalizada depois pela correlação
        const double pix = (img->hasSpacing ? img->spacingX * img->spacingY : 1.0) * 4.0;
        p.pos.push_back(items[i].pos);
        p.body.push_back(body * pix);
        if (ct)
            p.bone.push_back(bone * pix);
    }
    return p;
}

Shift bestShift(const Profile& a, const Profile& b, double maxShift, double minOverlap)
{
    Shift best;
    if (!a.valid() || !b.valid())
        return best;
    const double a0 = a.pos.front(), a1 = a.pos.back(), b0 = b.pos.front(), b1 = b.pos.back();
    const int na = int(std::floor(a1 - a0)) + 1, nb = int(std::floor(b1 - b0)) + 1;
    const std::vector<double> ab = resample(a.pos, a.body, a0, na), bb = resample(b.pos, b.body, b0, nb);
    const bool useBone = !a.bone.empty() && !b.bone.empty();
    const std::vector<double> ao = useBone ? resample(a.pos, a.bone, a0, na) : std::vector<double>();
    const std::vector<double> bo = useBone ? resample(b.pos, b.bone, b0, nb) : std::vector<double>();
    const double need = std::min({minOverlap, 0.5 * na, 0.5 * nb});
    // anterior(z + s) ~ atual(z): o índice i do atual (z = a0 + i) vai para j = a0 + i + s - b0
    best.score = -2;
    for (int s = int(-maxShift); s <= int(maxShift); ++s) {
        const int off = int(std::lround(a0 + s - b0));   // j = i + off
        const int i0 = std::max(0, -off), i1 = std::min(na, nb - off);
        const int n = i1 - i0;
        if (n < need)
            continue;
        double score = ncc(ab.data() + i0, bb.data() + i0 + off, n);
        if (useBone)
            score = 0.5 * score + 0.5 * ncc(ao.data() + i0, bo.data() + i0 + off, n);
        // empate: prefere deslocamento menor e sobreposição maior
        score -= 1e-5 * std::abs(s);
        if (score > best.score) {
            best.score = score;
            best.mm = s;
        }
    }
    best.ok = best.score > 0.5;
    best.score = std::max(0.0, best.score);
    return best;
}

} // namespace align
