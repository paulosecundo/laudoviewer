#include "Perfusion.h"
#include "DerivedImages.h"
#include "ImageCache.h"
#include "MrMetadata.h"

#include <QLocale>
#include <QRegularExpression>
#include <QtConcurrent/QtConcurrentMap>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

std::vector<perfusion::Phase> perfusion::findPhases(const StudyInfo& study, const SeriesPtr& active)
{
    std::vector<Phase> out;
    if (!active || !active->hasOrientation)
        return out;
    auto excluded = [](const SeriesInfo& s) {
        const QString d = s.description.toUpper();
        return mrmeta::uniformBValue(s) >= 0 || s.seriesUid.contains(QLatin1Char(':'))   // difusão, ADC, MPR
               || d.contains(QLatin1String("SUB")) || d.contains(QLatin1String("MIP"));
    };
    if (excluded(*active))
        return out;
    for (const SeriesPtr& s : study.series)
        if (s == active || (!excluded(*s) && mrmeta::sameStack(*active, *s)))
            out.push_back({s, mrmeta::meanAcquisitionTime(*s)});
    const bool allTimes = std::all_of(out.begin(), out.end(), [](const Phase& p) { return p.time >= 0; });
    const bool allTemporal = std::all_of(out.begin(), out.end(), [](const Phase& p) {
        return !p.series->images.empty() && p.series->images.front().temporalIndex > 0;
    });
    std::stable_sort(out.begin(), out.end(), [&](const Phase& a, const Phase& b) {
        if (allTimes && a.time != b.time)
            return a.time < b.time;
        if (allTemporal)
            return a.series->images.front().temporalIndex < b.series->images.front().temporalIndex;
        return a.series->seriesNumber < b.series->seriesNumber;
    });
    // Mesma hora em todas (ex.: sub-séries de uma série com a mesma hora): sem tempo
    if (out.size() > 1 && allTimes && out.front().time == out.back().time)
        for (Phase& p : out)
            p.time = -1;
    return out;
}

perfusion::Analysis perfusion::analyze(const std::vector<CurvePoint>& c)
{
    Analysis a;
    if (c.size() < 3 || c.front().mean <= 0)
        return a;
    const double s0 = c.front().mean;
    for (const CurvePoint& p : c)
        a.enhancementPct.push_back((p.mean - s0) / s0 * 100);
    a.peakIndex = int(std::max_element(c.begin() + 1, c.end(),
                                       [](const CurvePoint& x, const CurvePoint& y) { return x.mean < y.mean; })
                      - c.begin());
    a.peakPct = a.enhancementPct[size_t(a.peakIndex)];
    // Fase inicial: maior sinal até 2 min após a primeira fase; sem tempos, entre a 2ª e a 3ª fase
    const bool times = std::all_of(c.begin(), c.end(), [](const CurvePoint& p) { return p.time >= 0; });
    int last = std::min<int>(2, int(c.size()) - 2);
    if (times) {
        last = 1;
        for (int i = 1; i < int(c.size()) - 1; ++i)
            if (c[size_t(i)].time - c.front().time <= 120.0 + 1e-6)
                last = i;
    }
    a.earlyIndex = 1;
    for (int i = 2; i <= last; ++i)
        if (c[size_t(i)].mean > c[size_t(a.earlyIndex)].mean)
            a.earlyIndex = i;
    const double early = c[size_t(a.earlyIndex)].mean;
    a.initialPct = a.enhancementPct[size_t(a.earlyIndex)];
    if (early <= 0)
        return a;
    a.lateChangePct = (c.back().mean - early) / early * 100;
    a.type = a.lateChangePct > 10 ? CurveType::Persistent : a.lateChangePct < -10 ? CurveType::Washout : CurveType::Plateau;
    return a;
}

QString perfusion::Analysis::initialRate() const
{
    if (type == CurveType::Unknown)
        return {};
    return initialPct < 50 ? QStringLiteral("lento") : initialPct <= 100 ? QStringLiteral("médio") : QStringLiteral("rápido");
}

QString perfusion::Analysis::typeName() const
{
    switch (type) {
    case CurveType::Persistent: return QStringLiteral("tipo I (persistente)");
    case CurveType::Plateau: return QStringLiteral("tipo II (platô)");
    case CurveType::Washout: return QStringLiteral("tipo III (washout)");
    case CurveType::Unknown: break;
    }
    return QStringLiteral("indeterminada");
}

QString perfusion::Analysis::summary() const
{
    if (type == CurveType::Unknown)
        return QStringLiteral("Curva de realce indeterminada (são necessárias pelo menos 3 fases).");
    const QLocale br(QLocale::Portuguese, QLocale::Brazil);
    auto pct = [&](double v) { return (v > 0 ? QStringLiteral("+") : QString()) + br.toString(v, 'f', 0) + QStringLiteral("%"); };
    return QStringLiteral("Curva de realce %1: realce inicial %2 (%3), pico %4, variação tardia %5.")
        .arg(typeName(), initialRate(), pct(initialPct), pct(peakPct), pct(lateChangePct));
}

// ------------------------------------------------------------------ subtração e mapas

namespace {

// Imagens [corte][fase], na ordem dos cortes da 1ª fase
bool loadStack(const std::vector<perfusion::Phase>& phases, std::vector<std::vector<ImagePtr>>& imgs, QString* error)
{
    auto fail = [error](const QString& e) {
        if (error)
            *error = e;
        return false;
    };
    if (phases.size() < 2)
        return fail(QStringLiteral("São necessárias pelo menos 2 fases do dinâmico com os mesmos cortes"));
    const SeriesInfo& ref = *phases.front().series;
    std::vector<std::vector<int>> maps(phases.size());
    for (size_t k = 0; k < phases.size(); ++k)
        if (!mrmeta::sameStack(ref, *phases[k].series, &maps[k]))
            return fail(QStringLiteral("As fases do dinâmico não têm os mesmos cortes"));
    const size_t nPos = ref.images.size();
    imgs.assign(nPos, std::vector<ImagePtr>(phases.size()));
    for (size_t i = 0; i < nPos; ++i) {
        for (size_t k = 0; k < phases.size(); ++k) {
            QString err;
            const ImagePtr img = ImageCache::instance().get(phases[k].series->images[size_t(maps[k][i])], &err);
            if (!img)
                return fail(err);
            imgs[i][k] = img;
        }
        const ImagePtr& first = imgs[i][0];
        for (const ImagePtr& img : imgs[i])
            if (img->isColor || img->width != first->width || img->height != first->height)
                return fail(QStringLiteral("Fases do dinâmico com tamanhos de imagem diferentes"));
    }
    return true;
}

// Percentil q (0–1) de uma amostra (altera a ordem)
float percentile(std::vector<float>& v, double q)
{
    if (v.empty())
        return 0;
    const size_t i = std::min(v.size() - 1, size_t(double(v.size()) * q));
    std::nth_element(v.begin(), v.begin() + std::ptrdiff_t(i), v.end());
    return v[i];
}

QString baseDescription(const SeriesInfo& s)
{
    QString base = s.description;
    const int paren = base.lastIndexOf(QStringLiteral(" (fase"));
    if (paren > 0)
        base = base.left(paren);
    // Uma série por fase ("DYN fase 1"): tira o número da fase
    static const QRegularExpression phase(QStringLiteral("[\\s_-]*(fase|phase|ph)\\s*\\d+$"),
                                          QRegularExpression::CaseInsensitiveOption);
    const QString stripped = base;
    base.remove(phase);
    return base.trimmed().isEmpty() ? stripped : base.trimmed();
}

SeriesPtr makeSeries(const SeriesInfo& ref, const QString& uid, const QString& description,
                     const std::vector<ImagePtr>& images)
{
    auto series = std::make_shared<SeriesInfo>(ref);
    series->seriesUid = uid;
    series->description = description;
    series->images.clear();
    for (size_t i = 0; i < images.size(); ++i) {
        ImageRef r = ref.images[i];
        r.filePath = derived::add(images[i]);
        r.frame = 0;
        r.numberOfFrames = 1;
        r.sopInstanceUid.clear();
        r.temporalIndex = 0;
        r.acquisitionTime = -1;
        series->images.push_back(r);
    }
    return series;
}

void setRange(LoadedImage& img)
{
    float mn = 0, mx = 0;
    bool any = false;
    for (float v : img.pixels)
        if (!std::isnan(v)) {
            mn = any ? std::min(mn, v) : v;
            mx = any ? std::max(mx, v) : v;
            any = true;
        }
    img.minValue = mn;
    img.maxValue = mx;
}

} // namespace

QString perfusion::derivedSourceUid(const QString& uid)
{
    const int colon = uid.indexOf(QLatin1Char(':'));
    if (colon < 0)
        return {};
    const QString prefix = uid.left(colon);
    if (prefix.startsWith(QLatin1String("dce-")) || (prefix.startsWith(QLatin1String("sub")) && prefix.size() > 3))
        return uid.mid(colon + 1);
    return {};
}

std::vector<SeriesPtr> perfusion::subtractions(const std::vector<Phase>& phases, QString* error, std::atomic<int>* progress)
{
    std::vector<SeriesPtr> out;
    std::vector<std::vector<ImagePtr>> imgs;
    if (!loadStack(phases, imgs, error))
        return out;
    const SeriesInfo& ref = *phases.front().series;
    const QString base = baseDescription(ref);
    const size_t nPos = imgs.size();
    for (size_t k = 1; k < phases.size(); ++k) {
        std::vector<ImagePtr> results(nPos);
        std::vector<float> sample;
        std::vector<std::shared_ptr<LoadedImage>> made(nPos);
        for (size_t i = 0; i < nPos; ++i) {
            const LoadedImage& pre = *imgs[i][0];
            const LoadedImage& post = *imgs[i][k];
            auto d = std::make_shared<LoadedImage>(post);
            d->color = QImage();
            d->colormap = Colormap::None;
            d->underlay.reset();
            for (size_t p = 0; p < d->pixels.size(); ++p) {
                d->pixels[p] = post.pixels[p] - pre.pixels[p];
                if (p % 5 == 0 && d->pixels[p] > 0)
                    sample.push_back(d->pixels[p]);
            }
            setRange(*d);
            made[i] = d;
        }
        // Janela: do zero ao percentil 99,5 do realce positivo
        const float hi = std::max(1.0f, percentile(sample, 0.995));
        for (size_t i = 0; i < nPos; ++i) {
            made[i]->hasWindow = true;
            made[i]->windowCenter = made[i]->autoCenter = hi / 2.0;
            made[i]->windowWidth = made[i]->autoWidth = hi;
            made[i]->monochrome1 = false;
            made[i]->photometric = QStringLiteral("MONOCHROME2");
            results[i] = made[i];
        }
        out.push_back(makeSeries(ref, QStringLiteral("sub%1:").arg(k + 1) + ref.seriesUid,
                                 QStringLiteral("SUB fase %1 − fase 1 — %2").arg(k + 1).arg(base), results));
        if (progress)
            ++(*progress);
    }
    return out;
}

std::vector<SeriesPtr> perfusion::parametricMaps(const std::vector<Phase>& phases, QString* error,
                                                 std::atomic<int>* progress, double minInitialPct)
{
    std::vector<SeriesPtr> out;
    if (phases.size() < 3) {
        if (error)
            *error = QStringLiteral("Os mapas do dinâmico precisam de pelo menos 3 fases com os mesmos cortes");
        return out;
    }
    std::vector<std::vector<ImagePtr>> imgs;
    if (!loadStack(phases, imgs, error))
        return out;
    const size_t nPh = phases.size(), nPos = imgs.size();

    // Fases candidatas ao realce inicial: até 2 min após a 1ª (ou 2ª e 3ª sem horários), como em analyze()
    const bool times = std::all_of(phases.begin(), phases.end(), [](const Phase& p) { return p.time >= 0; });
    int last = std::min<int>(2, int(nPh) - 2);
    if (times) {
        last = 1;
        for (int i = 1; i < int(nPh) - 1; ++i)
            if (phases[size_t(i)].time - phases.front().time <= 120.0 + 1e-6)
                last = i;
    }

    // Limiar de fundo: 5% do percentil 99 da 1ª fase
    std::vector<float> sample;
    for (size_t i = 0; i < nPos; ++i) {
        const auto& p = imgs[i][0]->pixels;
        for (size_t j = 0; j < p.size(); j += 7)
            sample.push_back(p[j]);
    }
    const float threshold = 0.05f * percentile(sample, 0.99);
    const float nan = std::numeric_limits<float>::quiet_NaN();

    enum { Peak, WashIn, WashOut, Type, Count };
    std::vector<std::vector<ImagePtr>> results(Count, std::vector<ImagePtr>(nPos));
    std::vector<size_t> idx(nPos);
    std::iota(idx.begin(), idx.end(), size_t(0));
    QtConcurrent::blockingMap(idx, [&](size_t i) {
        const LoadedImage& pre = *imgs[i][0];
        const ImagePtr underlay = imgs[i][size_t(std::max(1, last))];
        std::shared_ptr<LoadedImage> m[Count];
        for (int t = 0; t < Count; ++t) {
            m[t] = std::make_shared<LoadedImage>(pre);
            m[t]->color = QImage();
            m[t]->underlay = underlay;
            m[t]->monochrome1 = false;
            m[t]->photometric = QStringLiteral("MONOCHROME2");
            m[t]->hasWindow = true;
            m[t]->units = QStringLiteral("%");
        }
        const size_t n = pre.pixels.size();
        for (size_t p = 0; p < n; ++p) {
            float peak = nan, washIn = nan, washOut = nan, type = nan;
            const float s0 = pre.pixels[p];
            if (s0 > threshold && s0 > 0) {
                float best = imgs[i][1]->pixels[p];
                for (size_t k = 2; k < nPh; ++k)
                    best = std::max(best, imgs[i][k]->pixels[p]);
                const float pk = (best - s0) / s0 * 100.f;
                if (pk >= 10.f) {
                    float early = imgs[i][1]->pixels[p];
                    for (int k = 2; k <= last; ++k)
                        early = std::max(early, imgs[i][size_t(k)]->pixels[p]);
                    peak = pk;
                    washIn = (early - s0) / s0 * 100.f;
                    if (washIn >= float(minInitialPct) && early > 0) {
                        washOut = (imgs[i][nPh - 1]->pixels[p] - early) / early * 100.f;
                        type = washOut > 10.f ? 1.f : washOut < -10.f ? 3.f : 2.f;
                    }
                }
            }
            m[Peak]->pixels[p] = peak;
            m[WashIn]->pixels[p] = washIn;
            m[WashOut]->pixels[p] = washOut;
            m[Type]->pixels[p] = type;
        }
        m[Peak]->colormap = m[WashIn]->colormap = Colormap::Hot;
        for (int t : {int(Peak), int(WashIn)}) {
            m[t]->windowCenter = m[t]->autoCenter = 100;
            m[t]->windowWidth = m[t]->autoWidth = 200;
        }
        m[WashOut]->colormap = Colormap::Diverging;
        m[WashOut]->windowCenter = m[WashOut]->autoCenter = 0;
        m[WashOut]->windowWidth = m[WashOut]->autoWidth = 60;
        m[Type]->colormap = Colormap::CurveType;
        m[Type]->units.clear();
        m[Type]->windowCenter = m[Type]->autoCenter = 2;
        m[Type]->windowWidth = m[Type]->autoWidth = 3;
        for (int t = 0; t < Count; ++t) {
            setRange(*m[t]);
            results[size_t(t)][i] = m[t];
        }
        if (progress)
            ++(*progress);
    });

    const SeriesInfo& ref = *phases.front().series;
    const QString base = baseDescription(ref);
    const QString uid = ref.seriesUid;
    out.push_back(makeSeries(ref, QStringLiteral("dce-pico:") + uid,
                             QStringLiteral("Mapa pico de realce (%) — %1").arg(base), results[Peak]));
    out.push_back(makeSeries(ref, QStringLiteral("dce-washin:") + uid,
                             QStringLiteral("Mapa wash-in (realce inicial, %) — %1").arg(base), results[WashIn]));
    out.push_back(makeSeries(ref, QStringLiteral("dce-washout:") + uid,
                             QStringLiteral("Mapa washout (variação tardia, %) — %1").arg(base), results[WashOut]));
    out.push_back(makeSeries(ref, QStringLiteral("dce-tipo:") + uid,
                             QStringLiteral("Mapa tipo de curva (I azul, II amarelo, III vermelho) — %1").arg(base),
                             results[Type]));
    return out;
}
