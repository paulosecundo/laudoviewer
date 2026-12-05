#include "CurvedMpr.h"

#include <QHash>
#include <QMutex>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>
#include <numeric>

#include "Mpr.h"

namespace cpr {

namespace {

QMutex s_mutex;
QHash<int, std::shared_ptr<const Curve>> s_curves;
int s_nextId = 1;

// Reamostra a polilinha em passos iguais de comprimento de arco
std::vector<Vec3> resample(const std::vector<Vec3>& pts, double step, double* total)
{
    std::vector<double> acc(pts.size(), 0.0);
    for (size_t i = 1; i < pts.size(); ++i)
        acc[i] = acc[i - 1] + (pts[i] - pts[i - 1]).length();
    *total = acc.back();
    std::vector<Vec3> out;
    if (*total <= 0)
        return out;
    const int n = int(std::floor(*total / step)) + 1;
    out.reserve(size_t(n));
    size_t seg = 1;
    for (int k = 0; k < n; ++k) {
        const double s = k * step;
        while (seg + 1 < pts.size() && acc[seg] < s)
            ++seg;
        const double len = acc[seg] - acc[seg - 1];
        const double t = len > 0 ? std::clamp((s - acc[seg - 1]) / len, 0.0, 1.0) : 0.0;
        out.push_back(pts[seg - 1] + (pts[seg] - pts[seg - 1]) * t);
    }
    return out;
}

} // namespace

double angleOf(const Curve& c, int k)
{
    return 180.0 * k / std::max(1, c.angles);
}

int registerCurve(int volumeId, const std::vector<Vec3>& control, const Vec3& viewNormal, double halfWidthMm, int angles,
                  double step)
{
    const VolumePtr vol = mpr::volume(volumeId);
    if (!vol || control.size() < 2)
        return -1;
    auto c = std::make_shared<Curve>();
    c->volumeId = volumeId;
    c->step = step > 0 ? step : std::clamp(std::min({vol->sx, vol->sy, vol->sliceGap}), 0.2, 2.0);
    c->halfWidthMm = std::clamp(halfWidthMm, 5.0, 200.0);
    c->angles = std::clamp(angles, 1, 180);
    c->viewNormal = viewNormal.normalized();
    c->points = resample(control, c->step, &c->lengthMm);
    if (c->lengthMm < 5 || c->points.size() < 3)
        return -1;
    // tangentes por diferença central, suavizadas numa janela de ±2 mm (evita torção em cantos)
    const int n = int(c->points.size());
    const int half = std::max(1, int(std::round(2.0 / c->step)));
    c->tangents.resize(size_t(n));
    for (int i = 0; i < n; ++i) {
        const Vec3 a = c->points[size_t(std::max(0, i - half))], b = c->points[size_t(std::min(n - 1, i + half))];
        c->tangents[size_t(i)] = (b - a).normalized();
    }
    QMutexLocker lock(&s_mutex);
    const int id = s_nextId++;
    s_curves.insert(id, c);
    return id;
}

std::shared_ptr<const Curve> curve(int id)
{
    QMutexLocker lock(&s_mutex);
    return s_curves.value(id);
}

void releaseCurvesOf(int volumeId)
{
    QMutexLocker lock(&s_mutex);
    for (auto it = s_curves.begin(); it != s_curves.end();)
        it = it.value()->volumeId == volumeId ? s_curves.erase(it) : std::next(it);
}

bool isVirtualPath(const QString& path)
{
    return path.startsWith(QLatin1String("cpr:"));
}

SeriesPtr makeSeries(int curveId)
{
    const auto c = curve(curveId);
    const VolumePtr vol = c ? mpr::volume(c->volumeId) : nullptr;
    if (!vol || !vol->source)
        return nullptr;
    const SeriesInfo& src = *vol->source;
    auto s = std::make_shared<SeriesInfo>();
    s->seriesUid = QStringLiteral("cpr:%1").arg(curveId);
    s->studyUid = src.studyUid;
    s->modality = src.modality;
    s->frameOfReferenceUid = QStringLiteral("cpr-for:%1").arg(curveId);   // sem linhas de referência com as outras
    s->bodyPart = src.bodyPart;
    s->seriesNumber = src.seriesNumber;
    s->description = QStringLiteral("MPR curvo (%1 mm) — %2")
                         .arg(QLocale(QLocale::Portuguese, QLocale::Brazil).toString(c->lengthMm, 'f', 0), src.description);
    for (int k = 0; k < c->angles; ++k) {
        ImageRef r;
        r.filePath = s->seriesUid + QLatin1Char(':') + QString::number(k);
        r.instanceNumber = k + 1;
        r.sortKey = k;
        s->images.push_back(r);
    }
    return s;
}

std::shared_ptr<FrameList> render(const QString& path, QString* error)
{
    const QStringList p = path.split(QLatin1Char(':'));
    const auto c = p.size() == 3 ? curve(p[1].toInt()) : nullptr;
    const VolumePtr vol = c ? mpr::volume(c->volumeId) : nullptr;
    if (!vol) {
        if (error)
            *error = QStringLiteral("Reconstrução curva não disponível (volume liberado).");
        return nullptr;
    }
    const int k = p[2].toInt();
    const double theta = angleOf(*c, k) * M_PI / 180.0;
    const int height = int(c->points.size());                          // ao longo do trajeto, de cima para baixo
    const int width = 2 * int(std::round(c->halfWidthMm / c->step)) + 1;   // através do trajeto
    const int mid = width / 2;
    auto img = std::make_shared<LoadedImage>();
    img->width = width;
    img->height = height;
    img->pixels.assign(size_t(width) * height, vol->background);
    std::vector<int> rows(static_cast<size_t>(height));
    std::iota(rows.begin(), rows.end(), 0);
    LoadedImage* out = img.get();
    QtConcurrent::blockingMap(rows, [&](int j) {
        const Vec3 t = c->tangents[size_t(j)];
        // ângulo 0: corte no plano em que o trajeto foi desenhado; gira em torno da tangente
        Vec3 across = c->viewNormal.cross(t);
        if (across.length() < 1e-6)   // trajeto perpendicular ao plano do desenho (não deveria acontecer)
            across = t.cross(Vec3(1, 0, 0)).length() > 1e-3 ? t.cross(Vec3(1, 0, 0)) : t.cross(Vec3(0, 1, 0));
        across = across.normalized();
        const Vec3 dir = mpr::rotate(across, t, theta);
        float* line = out->pixels.data() + size_t(j) * width;
        for (int i = 0; i < width; ++i) {
            bool inside = false;
            const float v = vol->sample(c->points[size_t(j)] + dir * ((i - mid) * c->step), &inside);
            if (inside)
                line[i] = v;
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
    img->spacingX = img->spacingY = c->step;
    img->spacingNote = QStringLiteral("MPR curvo · rotação %1°").arg(angleOf(*c, k), 0, 'f', 0);
    img->units = ref.units;
    img->photometric = QStringLiteral("MONOCHROME2");
    auto frames = std::make_shared<FrameList>();
    frames->push_back(img);
    return frames;
}

} // namespace cpr
