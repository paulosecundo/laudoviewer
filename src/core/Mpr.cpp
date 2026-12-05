#include "Mpr.h"
#include "CurvedMpr.h"
#include "ImageCache.h"

#include <QHash>
#include <QMutex>
#include <QStringList>
#include <QtConcurrent/QtConcurrentMap>
#include <algorithm>
#include <cmath>
#include <numeric>

// ---------------------------------------------------------------- volume

static float bilinear(const LoadedImage& img, double u, double v, bool* ok)
{
    if (u < -0.5 || v < -0.5 || u > img.width - 0.5 || v > img.height - 0.5) {
        *ok = false;
        return 0;
    }
    u = std::clamp(u, 0.0, double(img.width - 1));
    v = std::clamp(v, 0.0, double(img.height - 1));
    const int x0 = std::min(int(u), img.width - 2 < 0 ? 0 : img.width - 2);
    const int y0 = std::min(int(v), img.height - 2 < 0 ? 0 : img.height - 2);
    const int x1 = std::min(x0 + 1, img.width - 1), y1 = std::min(y0 + 1, img.height - 1);
    const double fx = u - x0, fy = v - y0;
    const float* p = img.pixels.data();
    const double a = p[size_t(y0) * img.width + x0] * (1 - fx) + p[size_t(y0) * img.width + x1] * fx;
    const double b = p[size_t(y1) * img.width + x0] * (1 - fx) + p[size_t(y1) * img.width + x1] * fx;
    *ok = true;
    return float(a * (1 - fy) + b * fy);
}

float Volume::sample(const Vec3& p, bool* inside) const
{
    const double t = (p - origins.front()).dot(normal);
    const double half = sliceGap / 2;
    if (t < z.front() - half || t > z.back() + half) {
        *inside = false;
        return background;
    }
    size_t k = size_t(std::upper_bound(z.begin(), z.end(), t) - z.begin());
    k = k == 0 ? 0 : k - 1;
    auto at = [&](size_t i, bool* ok) {
        const Vec3 d = p - origins[i];
        return bilinear(*slices[i], d.dot(row) / sx, d.dot(col) / sy, ok);
    };
    bool ok0 = false, ok1 = false;
    if (k + 1 >= slices.size() || t <= z[k]) {
        const float v = at(std::min(k, slices.size() - 1), &ok0);
        *inside = ok0;
        return ok0 ? v : background;
    }
    const double f = (t - z[k]) / std::max(1e-6, z[k + 1] - z[k]);
    const float a = at(k, &ok0), b = at(k + 1, &ok1);
    *inside = ok0 || ok1;
    if (ok0 && ok1)
        return float(a * (1 - f) + b * f);
    return ok0 ? a : ok1 ? b : background;
}

void Volume::corners(Vec3 out[8]) const
{
    int i = 0;
    for (size_t k : {size_t(0), slices.size() - 1})
        for (int y : {0, ny - 1})
            for (int x : {0, nx - 1})
                out[i++] = origins[k] + row * (x * sx) + col * (y * sy);
}

VolumePtr mpr::buildVolume(const SeriesPtr& series, QString* error, std::atomic<int>* progress)
{
    auto fail = [error](const QString& msg) {
        if (error)
            *error = msg;
        return VolumePtr();
    };
    if (!series || !series->hasOrientation || series->images.size() < 3)
        return fail(QStringLiteral("A reconstrução precisa de uma série de cortes paralelos (TC ou RM) com pelo menos 3 imagens."));
    auto vol = std::make_shared<Volume>();
    vol->source = series;
    struct Item {
        ImagePtr img;
        double z;
    };
    std::vector<Item> items;
    float minValue = std::numeric_limits<float>::max();
    for (const ImageRef& ref : series->images) {
        if (progress)
            ++(*progress);
        QString err;
        ImagePtr img = ImageCache::instance().get(ref, &err);
        if (!img)
            return fail(QStringLiteral("Falha ao ler %1: %2").arg(ref.filePath, err));
        if (img->isColor || !img->hasOrientation || !img->hasPosition || !img->hasSpacing)
            return fail(QStringLiteral("A série tem imagens sem geometria (orientação, posição ou espaçamento)."));
        if (items.empty()) {
            vol->nx = img->width;
            vol->ny = img->height;
            vol->sx = img->spacingX;
            vol->sy = img->spacingY;
            vol->row = img->rowDir.normalized();
            vol->col = img->colDir.normalized();
            vol->normal = vol->row.cross(vol->col).normalized();
        } else if (img->width != vol->nx || img->height != vol->ny
                   || std::abs(img->rowDir.normalized().dot(vol->row)) < 0.999
                   || std::abs(img->colDir.normalized().dot(vol->col)) < 0.999) {
            return fail(QStringLiteral("Os cortes da série não são todos paralelos e do mesmo tamanho (localizador ou "
                                       "várias orientações misturadas?)."));
        }
        items.push_back({img, 0});
        minValue = std::min(minValue, img->minValue);
    }
    const Vec3 o0 = items.front().img->position;
    for (Item& it : items)
        it.z = (it.img->position - o0).dot(vol->normal);
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.z < b.z; });
    std::vector<double> gaps;
    for (size_t i = 1; i < items.size(); ++i)
        gaps.push_back(items[i].z - items[i - 1].z);
    for (double g : gaps)
        if (g < 0.01)
            return fail(QStringLiteral("A série tem cortes repetidos na mesma posição (várias fases ou ecos misturados?). "
                                       "Abra uma fase de cada vez."));
    std::vector<double> sorted = gaps;
    std::nth_element(sorted.begin(), sorted.begin() + long(sorted.size() / 2), sorted.end());
    vol->sliceGap = sorted[sorted.size() / 2];
    for (const Item& it : items) {
        vol->slices.push_back(it.img);
        vol->origins.push_back(it.img->position);
    }
    const Vec3 base = vol->origins.front();
    for (const Vec3& o : vol->origins) {
        vol->z.push_back((o - base).dot(vol->normal));
        const Vec3 d = o - base;
        if (std::abs(d.dot(vol->row)) > vol->sx * 0.5 || std::abs(d.dot(vol->col)) > vol->sy * 0.5)
            vol->tilted = true;
    }
    vol->background = minValue;
    return vol;
}

// ---------------------------------------------------------------- registro de volumes

namespace {
QMutex s_regMutex;
QHash<int, VolumePtr> s_volumes;
int s_nextId = 1;
struct PlaneAxes {
    Vec3 u, v;
    bool reverse = false;
};
std::vector<PlaneAxes> s_planes; // planos oblíquos (índice = Plane - kCustomPlaneBase)

struct Geometry {
    Vec3 u, v, step;   // eixos da imagem (direita, baixo) e direção de avanço dos cortes
    Vec3 origin;       // posição do pixel (0,0) do primeiro corte
    int width = 0, height = 0, count = 0;
    double du = 1, dv = 1, ds = 1;
};

Geometry geometry(const Volume& vol, mpr::Plane plane)
{
    Geometry g;
    if (mpr::isOblique(plane)) {
        mpr::planeAxes(plane, &g.u, &g.v, &g.step);
    } else switch (plane) {
    case mpr::Plane::Axial: // cabeça → pés
        g.u = Vec3(1, 0, 0);
        g.v = Vec3(0, 1, 0);
        g.step = Vec3(0, 0, -1);
        break;
    case mpr::Plane::Coronal: // anterior → posterior
        g.u = Vec3(1, 0, 0);
        g.v = Vec3(0, 0, -1);
        g.step = Vec3(0, 1, 0);
        break;
    case mpr::Plane::Sagittal: // direita → esquerda
        g.u = Vec3(0, 1, 0);
        g.v = Vec3(0, 0, -1);
        g.step = Vec3(1, 0, 0);
        break;
    case mpr::Plane::Original: {
        g.u = vol.row;
        g.v = vol.col;
        // mesma ordem da série original
        const auto& imgs = vol.source->images;
        const bool ascending = imgs.front().position.dot(vol.normal) <= imgs.back().position.dot(vol.normal);
        g.step = ascending ? vol.normal : vol.normal * -1.0;
        break;
    }
    }
    const double iso = std::min(vol.sx, vol.sy);
    if (plane == mpr::Plane::Original) {
        g.du = vol.sx;
        g.dv = vol.sy;
        g.ds = vol.sliceGap;
    } else if (mpr::isOblique(plane)) {
        g.du = g.dv = iso;
        g.ds = std::max(iso, std::min(vol.sliceGap, 1.0));
    } else {
        g.du = g.dv = iso;
        // Avanço: resolução do eixo da aquisição mais alinhado à direção de avanço
        const double a = std::abs(g.step.dot(vol.normal));
        g.ds = a > 0.9 ? vol.sliceGap : iso;
    }
    Vec3 c[8];
    vol.corners(c);
    double minU = 1e18, maxU = -1e18, minV = 1e18, maxV = -1e18, minS = 1e18, maxS = -1e18;
    for (const Vec3& p : c) {
        minU = std::min(minU, p.dot(g.u));
        maxU = std::max(maxU, p.dot(g.u));
        minV = std::min(minV, p.dot(g.v));
        maxV = std::max(maxV, p.dot(g.v));
        minS = std::min(minS, p.dot(g.step));
        maxS = std::max(maxS, p.dot(g.step));
    }
    auto count = [](double extent, double d) { return std::clamp(int(std::floor(extent / d + 1e-6)) + 1, 1, 2048); };
    g.width = count(maxU - minU, g.du);
    g.height = count(maxV - minV, g.dv);
    g.count = count(maxS - minS, g.ds);
    g.origin = g.u * minU + g.v * minV + g.step * minS;
    return g;
}

QString seriesPrefix(int id, mpr::Plane plane, mpr::Mode mode, double thickness)
{
    return QStringLiteral("mpr:%1:%2:%3:%4").arg(id).arg(int(plane)).arg(int(mode)).arg(thickness, 0, 'f', 1);
}

} // namespace

Vec3 mpr::rotate(const Vec3& p, const Vec3& axis, double angle)
{
    // Rodrigues
    const double c = std::cos(angle), s = std::sin(angle);
    return p * c + axis.cross(p) * s + axis * (axis.dot(p) * (1 - c));
}

bool mpr::isOblique(Plane plane)
{
    return int(plane) >= kCustomPlaneBase;
}

mpr::Plane mpr::registerPlane(const Vec3& u0, const Vec3& v0, bool reverse)
{
    const Vec3 u = u0.normalized();
    const Vec3 v = (v0 - u * u.dot(v0)).normalized(); // ortogonaliza
    QMutexLocker lock(&s_regMutex);
    const double tol = std::cos(0.1 * 3.14159265358979 / 180);
    for (size_t i = 0; i < s_planes.size(); ++i)
        if (s_planes[i].u.dot(u) > tol && s_planes[i].v.dot(v) > tol && s_planes[i].reverse == reverse)
            return Plane(kCustomPlaneBase + int(i));
    s_planes.push_back({u, v, reverse});
    return Plane(kCustomPlaneBase + int(s_planes.size()) - 1);
}

bool mpr::planeAxes(Plane plane, Vec3* u, Vec3* v, Vec3* step)
{
    Vec3 w;
    switch (plane) {
    case Plane::Axial: *u = Vec3(1, 0, 0); *v = Vec3(0, 1, 0); w = Vec3(0, 0, -1); break;
    case Plane::Coronal: *u = Vec3(1, 0, 0); *v = Vec3(0, 0, -1); w = Vec3(0, 1, 0); break;
    case Plane::Sagittal: *u = Vec3(0, 1, 0); *v = Vec3(0, 0, -1); w = Vec3(1, 0, 0); break;
    default: break;
    }
    if (plane == Plane::Axial || plane == Plane::Coronal || plane == Plane::Sagittal) {
        if (step)
            *step = w;
        return true;
    }
    if (!isOblique(plane))
        return false;
    QMutexLocker lock(&s_regMutex);
    const size_t i = size_t(int(plane) - kCustomPlaneBase);
    if (i >= s_planes.size())
        return false;
    *u = s_planes[i].u;
    *v = s_planes[i].v;
    if (step)
        *step = u->cross(*v).normalized() * (s_planes[i].reverse ? -1.0 : 1.0);
    return true;
}

int mpr::registerVolume(const VolumePtr& volume)
{
    QMutexLocker lock(&s_regMutex);
    const int id = s_nextId++;
    s_volumes.insert(id, volume);
    return id;
}

VolumePtr mpr::volume(int id)
{
    QMutexLocker lock(&s_regMutex);
    return s_volumes.value(id);
}

static void dropThinSlices(int volumeId);   // abaixo, junto do cache de cortes finos

void mpr::releaseVolume(int id)
{
    {
        QMutexLocker lock(&s_regMutex);
        s_volumes.remove(id);
    }
    dropThinSlices(id);
    cpr::releaseCurvesOf(id);
}

QString mpr::planeName(Plane p)
{
    switch (p) {
    case Plane::Axial: return QStringLiteral("axial");
    case Plane::Coronal: return QStringLiteral("coronal");
    case Plane::Sagittal: return QStringLiteral("sagital");
    case Plane::Original: return QStringLiteral("plano original");
    }
    return isOblique(p) ? QStringLiteral("oblíquo") : QString();
}

QString mpr::modeName(Mode m)
{
    switch (m) {
    case Mode::Average: return QStringLiteral("MPR");
    case Mode::Mip: return QStringLiteral("MIP");
    case Mode::MinIp: return QStringLiteral("MinIP");
    }
    return {};
}

bool mpr::isVirtualPath(const QString& path)
{
    return path.startsWith(QLatin1String("mpr:"));
}

SeriesPtr mpr::makeSeries(int volumeId, Plane plane, Mode mode, double thickness)
{
    const VolumePtr vol = volume(volumeId);
    if (!vol)
        return nullptr;
    const Geometry g = geometry(*vol, plane);
    auto s = std::make_shared<SeriesInfo>();
    const SeriesInfo& src = *vol->source;
    const QString prefix = seriesPrefix(volumeId, plane, mode, thickness);
    s->seriesUid = prefix;
    s->studyUid = src.studyUid;
    s->modality = src.modality;
    s->frameOfReferenceUid = src.frameOfReferenceUid.isEmpty() ? QStringLiteral("mpr-for:") + src.seriesUid
                                                                : src.frameOfReferenceUid;
    s->bodyPart = src.bodyPart;
    s->seriesNumber = src.seriesNumber;
    const QString kind = thickness > 0 ? QStringLiteral("%1 %2 mm").arg(modeName(mode)).arg(thickness, 0, 'g', 3)
                                       : QStringLiteral("MPR");
    s->description = QStringLiteral("%1 %2 — %3").arg(kind, planeName(plane), src.description);
    s->hasOrientation = true;
    s->rowDir = g.u;
    s->colDir = g.v;
    s->normal = g.u.cross(g.v).normalized();
    s->images.reserve(size_t(g.count));
    for (int k = 0; k < g.count; ++k) {
        ImageRef r;
        r.filePath = prefix + QLatin1Char(':') + QString::number(k);
        r.instanceNumber = k + 1;
        r.hasPosition = true;
        r.position = g.origin + g.step * (k * g.ds);
        r.sortKey = r.position.dot(s->normal);
        s->images.push_back(r);
    }
    return s;
}

bool mpr::parseSeries(const SeriesPtr& series, Spec* spec)
{
    if (!series || !isVirtualPath(series->seriesUid))
        return false;
    const QStringList p = series->seriesUid.split(QLatin1Char(':'));
    if (p.size() < 5)
        return false;
    spec->volumeId = p[1].toInt();
    spec->plane = Plane(p[2].toInt());
    spec->mode = Mode(p[3].toInt());
    spec->thickness = p[4].toDouble();
    return true;
}

// ---------------------------------------------------------------- cortes finos em cache
// As projeções espessas (MIP, MinIP, média) combinam os cortes finos do mesmo plano. Os cortes finos ficam guardados:
// ao rolar uma espessura, só o corte que entra na espessura é calculado; o resto é uma combinação rápida.
namespace {

using ThinSlice = std::shared_ptr<const std::vector<float>>;   // NaN = fora do volume

struct ThinCache {
    struct Entry {
        ThinSlice pixels;
        quint64 lastUse = 0;
    };
    QMutex mutex;
    QHash<quint64, Entry> entries;
    size_t bytes = 0;
    size_t budget = size_t(320) * 1024 * 1024;
    quint64 tick = 0;
};
ThinCache& thinCache()
{
    static ThinCache c;
    return c;
}

quint64 thinKey(int volumeId, int plane, int k)
{
    return (quint64(quint32(volumeId)) << 40) | (quint64(quint32(plane) & 0xFFFFF) << 20) | quint64(quint32(k) & 0xFFFFF);
}

ThinSlice cachedThin(quint64 key)
{
    ThinCache& c = thinCache();
    QMutexLocker lock(&c.mutex);
    auto it = c.entries.find(key);
    if (it == c.entries.end())
        return nullptr;
    it->lastUse = ++c.tick;
    return it->pixels;
}

void storeThin(quint64 key, const ThinSlice& px)
{
    ThinCache& c = thinCache();
    QMutexLocker lock(&c.mutex);
    if (c.entries.contains(key))
        return;
    c.entries.insert(key, {px, ++c.tick});
    c.bytes += px->size() * sizeof(float);
    while (c.bytes > c.budget && c.entries.size() > 1) {
        auto oldest = c.entries.begin();
        for (auto it = c.entries.begin(); it != c.entries.end(); ++it)
            if (it->lastUse < oldest->lastUse)
                oldest = it;
        c.bytes -= oldest->pixels->size() * sizeof(float);
        c.entries.erase(oldest);
    }
}

// Corte fino k do plano (amostragem trilinear do volume)
std::vector<float> computeThin(const Volume& vol, const Geometry& g, int k, bool parallelRows)
{
    std::vector<float> px(size_t(g.width) * g.height, std::numeric_limits<float>::quiet_NaN());
    const Vec3 center = g.origin + g.step * (k * g.ds);
    auto row = [&](int j) {
        float* line = px.data() + size_t(j) * g.width;
        const Vec3 start = center + g.v * (j * g.dv);
        for (int i = 0; i < g.width; ++i) {
            bool inside = false;
            const float val = vol.sample(start + g.u * (i * g.du), &inside);
            if (inside)
                line[i] = val;
        }
    };
    if (parallelRows) {
        std::vector<int> rows(size_t(g.height));
        std::iota(rows.begin(), rows.end(), 0);
        QtConcurrent::blockingMap(rows, row);
    } else {
        for (int j = 0; j < g.height; ++j)
            row(j);
    }
    return px;
}

} // namespace

static void dropThinSlices(int volumeId)
{
    ThinCache& c = thinCache();
    QMutexLocker lock(&c.mutex);
    for (auto it = c.entries.begin(); it != c.entries.end();) {
        if (int(it.key() >> 40) == volumeId) {
            c.bytes -= it->pixels->size() * sizeof(float);
            it = c.entries.erase(it);
        } else {
            ++it;
        }
    }
}

void mpr::clearSliceCache()
{
    ThinCache& c = thinCache();
    QMutexLocker lock(&c.mutex);
    c.entries.clear();
    c.bytes = 0;
}

size_t mpr::sliceCacheCount()
{
    ThinCache& c = thinCache();
    QMutexLocker lock(&c.mutex);
    return size_t(c.entries.size());
}

std::shared_ptr<FrameList> mpr::render(const QString& path, QString* error)
{
    const QStringList p = path.split(QLatin1Char(':'));
    const int volumeId = p.size() == 6 ? p[1].toInt() : -1;
    const VolumePtr vol = volumeId >= 0 ? volume(volumeId) : nullptr;
    if (!vol) {
        if (error)
            *error = QStringLiteral("Reconstrução indisponível (volume liberado)");
        return nullptr;
    }
    const Plane plane = Plane(p[2].toInt());
    const Mode mode = Mode(p[3].toInt());
    const double thickness = p[4].toDouble();
    const int k = p[5].toInt();
    const Geometry g = geometry(*vol, plane);
    const Vec3 center = g.origin + g.step * (k * g.ds);

    // Cortes finos que cobrem a espessura (centro ± metade), no espaçamento do plano
    int lo = k, hi = k;
    if (thickness > 0) {
        const double half = thickness / 2 / g.ds;
        lo = std::max(0, int(std::ceil(k - half - 1e-6)));
        hi = std::min(g.count - 1, int(std::floor(k + half + 1e-6)));
        if (lo > hi)
            lo = hi = std::clamp(k, 0, g.count - 1);
    }
    std::vector<ThinSlice> slabs(size_t(hi - lo + 1));
    std::vector<int> missing;
    for (int s = lo; s <= hi; ++s) {
        slabs[size_t(s - lo)] = cachedThin(thinKey(volumeId, int(plane), s));
        if (!slabs[size_t(s - lo)])
            missing.push_back(s);
    }
    if (missing.size() == 1) {   // caso comum ao rolar: um corte novo, linhas em paralelo
        auto px = std::make_shared<const std::vector<float>>(computeThin(*vol, g, missing[0], true));
        storeThin(thinKey(volumeId, int(plane), missing[0]), px);
        slabs[size_t(missing[0] - lo)] = px;
    } else if (!missing.empty()) {   // vários: um corte por núcleo
        QtConcurrent::blockingMap(missing, [&](int s) {
            auto px = std::make_shared<const std::vector<float>>(computeThin(*vol, g, s, false));
            storeThin(thinKey(volumeId, int(plane), s), px);
            slabs[size_t(s - lo)] = px;   // cada s tem sua posição: sem disputa
        });
    }

    auto img = std::make_shared<LoadedImage>();
    img->width = g.width;
    img->height = g.height;
    img->pixels.assign(size_t(g.width) * g.height, vol->background);
    std::vector<int> rows(size_t(g.height));
    std::iota(rows.begin(), rows.end(), 0);
    LoadedImage* out = img.get();
    const float bg = vol->background;
    QtConcurrent::blockingMap(rows, [&](int j) {
        float* line = out->pixels.data() + size_t(j) * g.width;
        const size_t off = size_t(j) * g.width;
        if (slabs.size() == 1) {
            const float* src = slabs[0]->data() + off;
            for (int i = 0; i < g.width; ++i)
                line[i] = std::isnan(src[i]) ? bg : src[i];
            return;
        }
        for (int i = 0; i < g.width; ++i) {
            double acc = 0;
            float best = mode == Mode::MinIp ? std::numeric_limits<float>::max() : std::numeric_limits<float>::lowest();
            int hits = 0;
            for (const ThinSlice& sl : slabs) {
                const float val = (*sl)[off + size_t(i)];
                if (std::isnan(val))
                    continue;
                ++hits;
                acc += val;
                best = mode == Mode::MinIp ? std::min(best, val) : std::max(best, val);
            }
            if (hits)
                line[i] = mode == Mode::Average ? float(acc / hits) : best;
        }
    });

    const LoadedImage& ref = *vol->slices[vol->slices.size() / 2];
    auto [mn, mx] = std::minmax_element(img->pixels.begin(), img->pixels.end());
    img->minValue = *mn;
    img->maxValue = *mx;
    img->hasWindow = ref.hasWindow;
    img->windowCenter = ref.windowCenter;
    img->windowWidth = ref.windowWidth;
    img->autoCenter = ref.autoCenter;
    img->autoWidth = ref.autoWidth;
    img->hasSpacing = true;
    img->spacingX = g.du;
    img->spacingY = g.dv;
    img->hasOrientation = true;
    img->rowDir = g.u;
    img->colDir = g.v;
    img->hasPosition = true;
    img->position = center;
    img->sliceThickness = thickness > 0 ? thickness : g.ds;
    img->units = ref.units;
    img->photometric = QStringLiteral("MONOCHROME2");
    auto frames = std::make_shared<FrameList>();
    frames->push_back(img);
    return frames;
}
