#include "Diffusion.h"
#include "DerivedImages.h"
#include "ImageCache.h"
#include "MrMetadata.h"

#include <QtConcurrent/QtConcurrentMap>
#include <algorithm>
#include <cmath>
#include <numeric>

QString diffusion::adcUnits()
{
    return QStringLiteral("×10⁻⁶ mm²/s");
}

std::vector<diffusion::BSeries> diffusion::findBSeries(const StudyInfo& study, const SeriesPtr& active)
{
    std::vector<BSeries> out;
    if (!active || mrmeta::uniformBValue(*active) < 0)
        return out;
    for (const SeriesPtr& s : study.series) {
        const double b = mrmeta::uniformBValue(*s);
        if (b < 0 || (s != active && !mrmeta::sameStack(*active, *s)))
            continue;
        out.push_back({s, b});
    }
    std::stable_sort(out.begin(), out.end(), [](const BSeries& a, const BSeries& b) { return a.b < b.b; });
    if (out.empty() || out.front().b == out.back().b)
        out.clear();
    return out;
}

SeriesPtr diffusion::computeAdc(const std::vector<BSeries>& set, QString* error, std::atomic<int>* progress)
{
    auto fail = [error](const QString& e) {
        if (error)
            *error = e;
        return SeriesPtr();
    };
    if (set.size() < 2 || set.front().b == set.back().b)
        return fail(QStringLiteral("O mapa ADC precisa de pelo menos dois valores de b diferentes na mesma pilha de cortes"));
    const SeriesInfo& ref = *set.front().series; // menor b
    std::vector<std::vector<int>> maps(set.size());
    for (size_t k = 0; k < set.size(); ++k)
        if (!mrmeta::sameStack(ref, *set[k].series, &maps[k]))
            return fail(QStringLiteral("As séries de difusão não têm os mesmos cortes"));

    // Imagens de cada corte e de cada b
    const size_t nPos = ref.images.size();
    std::vector<std::vector<ImagePtr>> imgs(nPos, std::vector<ImagePtr>(set.size()));
    for (size_t i = 0; i < nPos; ++i) {
        for (size_t k = 0; k < set.size(); ++k) {
            QString err;
            const ImagePtr img = ImageCache::instance().get(set[k].series->images[size_t(maps[k][i])], &err);
            if (!img)
                return fail(err);
            imgs[i][k] = img;
        }
        const ImagePtr& first = imgs[i][0];
        for (const ImagePtr& img : imgs[i])
            if (img->isColor || img->width != first->width || img->height != first->height)
                return fail(QStringLiteral("Imagens de difusão com tamanhos diferentes"));
    }

    // Limiar de fundo: 5% do percentil 99 do sinal no menor b (amostrado em todo o volume)
    std::vector<float> sample;
    for (size_t i = 0; i < nPos; ++i) {
        const auto& p = imgs[i][0]->pixels;
        for (size_t j = 0; j < p.size(); j += 7)
            sample.push_back(p[j]);
    }
    float threshold = 0;
    if (!sample.empty()) {
        const size_t q = std::min(sample.size() - 1, sample.size() * 99 / 100);
        std::nth_element(sample.begin(), sample.begin() + q, sample.end());
        threshold = 0.05f * sample[q];
    }

    // Termos fixos do ajuste (todos os b valem para todos os pixels com sinal positivo)
    const size_t nb = set.size();
    std::vector<double> bs(nb);
    for (size_t k = 0; k < nb; ++k)
        bs[k] = set[k].b;

    auto series = std::make_shared<SeriesInfo>(ref);
    series->seriesUid = QStringLiteral("adc:") + ref.seriesUid;
    QString base = ref.description;
    const int paren = base.lastIndexOf(QStringLiteral(" (b ="));
    if (paren > 0)
        base = base.left(paren);
    QStringList bl;
    for (const BSeries& b : set)
        if (!bl.contains(QString::number(b.b, 'g', 6)))
            bl << QString::number(b.b, 'g', 6);
    series->description = QStringLiteral("Mapa ADC (b %1) — %2").arg(bl.join(QLatin1Char('/')), base);
    series->images.clear();

    std::vector<ImagePtr> results(nPos);
    std::vector<size_t> idx(nPos);
    std::iota(idx.begin(), idx.end(), size_t(0));
    QtConcurrent::blockingMap(idx, [&](size_t i) {
        const ImagePtr& b0 = imgs[i][0];
        auto out = std::make_shared<LoadedImage>(*b0);
        out->color = QImage();
        out->units = adcUnits();
        const size_t n = b0->pixels.size();
        std::vector<double> x(nb), y(nb);
        float mn = 0, mx = 0;
        for (size_t p = 0; p < n; ++p) {
            float adc = 0;
            if (b0->pixels[p] > threshold) {
                int m = 0;
                for (size_t k = 0; k < nb; ++k) {
                    const float s = imgs[i][k]->pixels[p];
                    if (s > 0) {
                        x[size_t(m)] = bs[k];
                        y[size_t(m)] = std::log(double(s));
                        ++m;
                    }
                }
                if (m >= 2) {
                    double sx = 0, sy = 0, sxx = 0, sxy = 0;
                    for (int k = 0; k < m; ++k) {
                        sx += x[size_t(k)];
                        sy += y[size_t(k)];
                        sxx += x[size_t(k)] * x[size_t(k)];
                        sxy += x[size_t(k)] * y[size_t(k)];
                    }
                    const double den = m * sxx - sx * sx;
                    if (den > 0) {
                        const double slope = (m * sxy - sx * sy) / den;
                        adc = float(std::clamp(-slope * 1e6, 0.0, 5000.0));
                    }
                }
            }
            out->pixels[p] = adc;
            mx = std::max(mx, adc);
        }
        out->minValue = mn;
        out->maxValue = mx;
        out->hasWindow = true;     // janela usual do ADC
        out->windowCenter = 1200;
        out->windowWidth = 2400;
        out->autoCenter = 1200;
        out->autoWidth = 2400;
        out->monochrome1 = false;
        out->photometric = QStringLiteral("MONOCHROME2");
        results[i] = out;
        if (progress)
            ++(*progress);
    });
    for (size_t i = 0; i < nPos; ++i) {
        ImageRef r = ref.images[i];
        r.filePath = derived::add(results[i]);
        r.frame = 0;
        r.numberOfFrames = 1;
        r.sopInstanceUid.clear();
        r.bValue = -1;
        series->images.push_back(r);
    }
    return series;
}
