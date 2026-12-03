#include "Perfusion.h"
#include "MrMetadata.h"

#include <QLocale>
#include <algorithm>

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
