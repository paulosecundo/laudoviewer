#include "Subtraction.h"
#include "DerivedImages.h"
#include "ImageCache.h"

#include <QHash>
#include <QtConcurrent/QtConcurrentMap>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace subtraction {

namespace {

QHash<QString, std::shared_ptr<Manual>>& registry()
{
    static QHash<QString, std::shared_ptr<Manual>> r;
    return r;
}

bool usable(const LoadedImage& i)
{
    return !i.isColor && i.hasSpacing && i.hasOrientation && i.hasPosition && !i.pixels.empty() && i.spacingX > 0 && i.spacingY > 0;
}

QString shortName(const SeriesInfo& s)
{
    return s.description.trimmed().isEmpty() ? QStringLiteral("Série %1").arg(s.seriesNumber) : s.description.trimmed();
}

} // namespace

std::shared_ptr<LoadedImage> subtract(const LoadedImage& pre, const LoadedImage& post, const Shift& s, double* residual)
{
    if (!usable(pre) || !usable(post))
        return nullptr;
    auto out = std::make_shared<LoadedImage>(post);
    out->color = QImage();
    out->colormap = Colormap::None;
    out->underlay.reset();
    out->monochrome1 = false;
    out->photometric = QStringLiteral("MONOCHROME2");
    // Pixel do pós (x, y) → ponto do pré antes do movimento → pixel do pré: transformação afim
    const double a = s.angle * M_PI / 180, c = std::cos(a), n = std::sin(a);
    const double cx = (post.width - 1) / 2.0 * post.spacingX, cy = (post.height - 1) / 2.0 * post.spacingY;
    const Vec3 origin = post.position - pre.position;
    const auto toPre = [&](double x, double y, double* px, double* py) {
        const double u = x * post.spacingX - cx - s.dx, v = y * post.spacingY - cy - s.dy;
        const double mx = c * u + n * v + cx, my = -n * u + c * v + cy;   // giro inverso
        const Vec3 d = origin + post.rowDir * mx + post.colDir * my;
        *px = d.dot(pre.rowDir) / pre.spacingX;
        *py = d.dot(pre.colDir) / pre.spacingY;
    };
    double x0, y0, xx, xy, yx, yy;
    toPre(0, 0, &x0, &y0);
    toPre(1, 0, &xx, &xy);
    toPre(0, 1, &yx, &yy);
    xx -= x0, xy -= y0, yx -= x0, yy -= y0;
    const int w = pre.width, h = pre.height;
    const double eps = 1e-6;
    double negative = 0;
    size_t used = 0;
    float mn = std::numeric_limits<float>::max(), mx = std::numeric_limits<float>::lowest();
    for (int y = 0; y < post.height; ++y)
        for (int x = 0; x < post.width; ++x) {
            const size_t k = size_t(y) * size_t(post.width) + size_t(x);
            double px = x0 + xx * x + yx * y, py = y0 + xy * x + yy * y;
            float d = 0;
            if (px >= -0.5 - eps && py >= -0.5 - eps && px <= w - 0.5 + eps && py <= h - 0.5 + eps) {
                if (std::abs(px - std::round(px)) < eps)   // sem movimento: o próprio pixel, sem interpolar
                    px = std::round(px);
                if (std::abs(py - std::round(py)) < eps)
                    py = std::round(py);
                px = std::clamp(px, 0.0, double(w - 1));
                py = std::clamp(py, 0.0, double(h - 1));
                const int ix = std::min(int(px), std::max(0, w - 2)), iy = std::min(int(py), std::max(0, h - 2));
                const int jx = std::min(ix + 1, w - 1), jy = std::min(iy + 1, h - 1);
                const double fx = px - ix, fy = py - iy;
                const double v = (1 - fy) * ((1 - fx) * pre.valueAt(ix, iy) + fx * pre.valueAt(jx, iy))
                                 + fy * ((1 - fx) * pre.valueAt(ix, jy) + fx * pre.valueAt(jx, jy));
                d = float(post.pixels[k] - v);
                if (std::isnan(d))
                    d = 0;
                negative += d < 0 ? -double(d) : 0.0;
                ++used;
            }
            out->pixels[k] = d;
            mn = std::min(mn, d);
            mx = std::max(mx, d);
        }
    out->minValue = mn;
    out->maxValue = mx;
    if (residual)
        *residual = used ? negative / double(used) : 0;
    return out;
}

QString Manual::uidFor(const SeriesInfo& pre, const SeriesInfo& post)
{
    // "sub…:<uid do pré>": reconhecida como subtração (não vira fase; mapas e curva usam a origem)
    return QStringLiteral("subm-%1:%2").arg(QString(post.seriesUid).replace(QLatin1Char(':'), QLatin1Char('_')), pre.seriesUid);
}

std::shared_ptr<Manual> Manual::find(const QString& uid)
{
    return registry().value(uid);
}

std::shared_ptr<Manual> Manual::create(const SeriesPtr& pre, const SeriesPtr& post, QString* error)
{
    const auto fail = [error](const QString& e) {
        if (error)
            *error = e;
        return std::shared_ptr<Manual>();
    };
    if (!pre || !post || pre == post)
        return fail(QStringLiteral("Escolha duas séries diferentes"));
    if (!pre->hasOrientation || !post->hasOrientation
        || std::abs(pre->normal.normalized().dot(post->normal.normalized())) < 0.999)
        return fail(QStringLiteral("As duas séries precisam estar no mesmo plano"));
    auto m = std::make_shared<Manual>();
    m->m_pre = pre;
    m->m_post = post;
    // Corte do pré mais próximo de cada corte do pós, com tolerância de metade do espaçamento entre os cortes do pré
    const Vec3 n = post->normal.normalized();
    std::vector<ImageRef> stack;
    for (const ImageRef& r : pre->images)
        if (r.hasPosition)
            stack.push_back(r);
    std::stable_sort(stack.begin(), stack.end(),
                     [&](const ImageRef& a, const ImageRef& b) { return a.position.dot(n) < b.position.dot(n); });
    std::vector<double>& z = m->m_stackZ;
    for (const ImageRef& r : stack)
        if (const double at = r.position.dot(n); z.empty() || at - z.back() > 0.01) {
            z.push_back(at);
            m->m_stack.push_back(r);
        }
    double gap = 0;
    for (size_t i = 1; i < z.size(); ++i)
        if (z[i] - z[i - 1] > 0.01 && (gap == 0 || z[i] - z[i - 1] < gap))
            gap = z[i] - z[i - 1];
    m->m_gap = gap;
    if (m->m_stack.size() > 1)
        m->m_preReversed = pre->images.front().position.dot(n) > pre->images.back().position.dot(n);
    const double tolerance = std::max(0.5, gap * 0.5) + 1e-3;
    for (const ImageRef& r : post->images) {
        size_t best = z.size();
        double dist = tolerance;
        if (r.hasPosition)
            for (size_t k = 0; k < z.size(); ++k)
                if (const double d = std::abs(z[k] - r.position.dot(n)); d <= dist && (best == z.size() || d < dist)) {
                    dist = d;
                    best = k;
                }
        if (best == z.size()) {
            ++m->m_skipped;
            continue;
        }
        m->m_match.push_back(best);
        m->m_postRefs.push_back(r);
    }
    const size_t count = m->m_postRefs.size();
    if (count == 0)
        return fail(QStringLiteral("As duas séries não têm cortes nas mesmas posições"));
    m->m_direction = m->m_postRefs.back().position.dot(n) >= m->m_postRefs.front().position.dot(n) ? 1 : -1;
    m->m_shifts.assign(count, {});
    m->m_dirty.assign(count, 0);
    m->m_residual.assign(count, 0);
    m->m_original.assign(count, 0);

    std::vector<std::shared_ptr<LoadedImage>> made(count);
    std::vector<QString> errors(count);
    std::vector<size_t> idx(count);
    std::iota(idx.begin(), idx.end(), size_t(0));
    QtConcurrent::blockingMap(idx, [&](size_t i) {
        const ImagePtr a = ImageCache::instance().get(m->m_stack[m->m_match[i]], &errors[i]);
        const ImagePtr b = a ? ImageCache::instance().get(m->m_postRefs[i], &errors[i]) : nullptr;
        if (a && b) {
            made[i] = subtract(*a, *b, {}, &m->m_original[i]);
            if (!made[i])
                errors[i] = QStringLiteral("Imagens sem posição, espaçamento ou em cores não podem ser subtraídas");
        }
        m->m_residual[i] = m->m_original[i];
    });
    for (size_t i = 0; i < count; ++i)
        if (!made[i])
            return fail(errors[i].isEmpty() ? QStringLiteral("Falha ao ler as imagens") : errors[i]);
    // Janela: do zero ao percentil 99,5 do realce positivo, a mesma em todos os cortes e em todos os ajustes
    std::vector<float> sample;
    for (const auto& img : made)
        for (size_t p = 0; p < img->pixels.size(); p += 7)
            if (img->pixels[p] > 0)
                sample.push_back(img->pixels[p]);
    if (!sample.empty()) {
        const size_t k = std::min(sample.size() - 1, size_t(double(sample.size()) * 0.995));
        std::nth_element(sample.begin(), sample.begin() + std::ptrdiff_t(k), sample.end());
        m->m_top = std::max(1.0, double(sample[k]));
    }
    auto series = std::make_shared<SeriesInfo>(*post);
    series->seriesUid = uidFor(*pre, *post);
    series->images.clear();
    for (size_t i = 0; i < count; ++i) {
        LoadedImage& img = *made[i];
        img.hasWindow = true;
        img.windowCenter = img.autoCenter = m->m_top / 2;
        img.windowWidth = img.autoWidth = m->m_top;
        ImageRef r = m->m_postRefs[i];
        r.filePath = derived::add(made[i]);
        r.frame = 0;
        r.numberOfFrames = 1;
        r.sopInstanceUid.clear();
        r.temporalIndex = 0;
        r.acquisitionTime = -1;
        series->images.push_back(r);
    }
    m->m_series = series;
    m->updateDescription();
    return m;
}

void Manual::registerSession(const std::shared_ptr<Manual>& m)
{
    registry().insert(m->series()->seriesUid, m);
}

void Manual::setShift(int i, const Shift& s)
{
    // arredonda os restos de somas e voltas (0,1 + 0,2 − 0,3)
    const auto r = [](double v) { return std::abs(v) < 1e-6 ? 0.0 : v; };
    m_shifts[size_t(i)] = {r(s.dx), r(s.dy), r(s.angle), r(s.dz)};
    m_dirty[size_t(i)] = 1;
}

bool Manual::locate(int i, double dz, size_t* lower, double* fraction) const
{
    const size_t k = m_match[size_t(i)];
    *lower = k;
    *fraction = 0;
    if (dz == 0)
        return true;
    // o pré andou +dz na direção dos próximos cortes: o que está aqui veio de dz antes
    const double z = m_stackZ[k] - dz * m_direction, edge = m_gap / 2 + 1e-6;
    if (z < m_stackZ.front() - edge || z > m_stackZ.back() + edge)
        return false;
    const double at = std::clamp(z, m_stackZ.front(), m_stackZ.back());
    const size_t up = size_t(std::upper_bound(m_stackZ.begin(), m_stackZ.end(), at) - m_stackZ.begin());
    *lower = up == 0 ? 0 : up - 1;
    if (*lower + 1 < m_stackZ.size())
        *fraction = (at - m_stackZ[*lower]) / (m_stackZ[*lower + 1] - m_stackZ[*lower]);
    if (*fraction < 1e-6)
        *fraction = 0;
    if (*fraction > 1 - 1e-6) {
        ++*lower;
        *fraction = 0;
    }
    return true;
}

double Manual::preSlice(int i) const
{
    size_t k = 0;
    double f = 0;
    if (!locate(i, m_shifts[size_t(i)].dz, &k, &f))
        return -1;
    const double at = double(k) + f + 1;
    return m_preReversed ? double(m_stack.size()) + 1 - at : at;
}

ImagePtr Manual::preImage(int i, double dz) const
{
    size_t k = 0;
    double f = 0;
    if (!locate(i, dz, &k, &f))
        return nullptr;
    const ImagePtr a = ImageCache::instance().get(m_stack[k]);
    if (!a || f == 0)
        return a;
    const ImagePtr b = ImageCache::instance().get(m_stack[k + 1]);
    if (!b || !usable(*a) || !usable(*b) || a->width != b->width || a->height != b->height)
        return b && f > 0.5 ? b : a;
    auto mix = std::make_shared<LoadedImage>(*a);
    const float w = float(f);
    for (size_t p = 0; p < mix->pixels.size(); ++p)
        mix->pixels[p] = a->pixels[p] * (1 - w) + b->pixels[p] * w;
    mix->position = a->position * (1 - f) + b->position * f;
    return mix;
}

void Manual::recompute(int i)
{
    render(i);
    updateDescription();
}

void Manual::render(int i)
{
    const size_t k = size_t(i);
    const ImagePtr b = ImageCache::instance().get(m_postRefs[k]);
    if (!b)
        return;
    double residual = 0;
    std::shared_ptr<LoadedImage> img;
    if (preSlice(i) < 0) {   // fora da pilha do pré: não há o que subtrair
        const ImagePtr any = ImageCache::instance().get(m_stack[m_match[k]]);
        img = any ? subtract(*any, *b, {}) : nullptr;
        if (img) {
            std::fill(img->pixels.begin(), img->pixels.end(), 0.f);
            img->minValue = img->maxValue = 0;
        }
    } else if (const ImagePtr a = preImage(i, m_shifts[k].dz)) {
        img = subtract(*a, *b, m_shifts[k], &residual);
    }
    if (!img)
        return;
    img->hasWindow = true;
    img->windowCenter = img->autoCenter = m_top / 2;
    img->windowWidth = img->autoWidth = m_top;
    m_residual[k] = residual;
    m_dirty[k] = 0;
    derived::replace(m_series->images[k].filePath, img);
    ImageCache::instance().remove(m_series->images[k].filePath);
}

std::vector<int> Manual::recomputePending()
{
    std::vector<int> todo;
    for (int i = 0; i < count(); ++i)
        if (m_dirty[size_t(i)])
            todo.push_back(i);
    std::vector<int> work = todo;
    QtConcurrent::blockingMap(work, [this](int i) { render(i); });
    updateDescription();
    return todo;
}

int Manual::correctedCount() const
{
    return int(std::count_if(m_shifts.begin(), m_shifts.end(), [](const Shift& s) { return !s.isNull(); }));
}

void Manual::updateDescription()
{
    QString d = QStringLiteral("SUB manual: %1 − %2").arg(shortName(*m_post), shortName(*m_pre));
    if (correctedCount() > 0)
        d += QStringLiteral(" (movimento corrigido)");
    if (m_series->description != d)
        m_series->description = d;
}

std::vector<SeriesPtr> candidates(const StudyInfo& study)
{
    std::vector<SeriesPtr> out;
    for (const SeriesPtr& s : study.series)
        if (s->hasOrientation && s->images.size() > 1 && !s->seriesUid.contains(QLatin1Char(':')))
            out.push_back(s);
    return out;
}

} // namespace subtraction
