#include "OrganVolumetry.h"
#include <QLocale>
#include <QStringList>
#include <algorithm>
#include <array>
#include <cmath>

namespace organ {

namespace {

QString num(double v, int decimals = 0)
{
    return QLocale(QLocale::Portuguese, QLocale::Brazil).toString(v, 'f', decimals);
}

// Autovalores/autovetores de matriz 3×3 simétrica (Jacobi). Colunas de v = autovetores.
void jacobi(std::array<std::array<double, 3>, 3> a, std::array<double, 3>& w, std::array<std::array<double, 3>, 3>& v)
{
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            v[i][j] = i == j ? 1 : 0;
    for (int sweep = 0; sweep < 50; ++sweep) {
        const double off = std::abs(a[0][1]) + std::abs(a[0][2]) + std::abs(a[1][2]);
        if (off < 1e-12)
            break;
        for (int p = 0; p < 2; ++p)
            for (int q = p + 1; q < 3; ++q) {
                if (std::abs(a[p][q]) < 1e-15)
                    continue;
                const double theta = (a[q][q] - a[p][p]) / (2 * a[p][q]);
                const double t = (theta >= 0 ? 1 : -1) / (std::abs(theta) + std::sqrt(theta * theta + 1));
                const double c = 1 / std::sqrt(t * t + 1), s = t * c;
                for (int k = 0; k < 3; ++k) {   // A' = Jᵀ A J
                    const double akp = a[k][p], akq = a[k][q];
                    a[k][p] = c * akp - s * akq;
                    a[k][q] = s * akp + c * akq;
                }
                for (int k = 0; k < 3; ++k) {
                    const double apk = a[p][k], aqk = a[q][k];
                    a[p][k] = c * apk - s * aqk;
                    a[q][k] = s * apk + c * aqk;
                }
                for (int k = 0; k < 3; ++k) {
                    const double vkp = v[k][p], vkq = v[k][q];
                    v[k][p] = c * vkp - s * vkq;
                    v[k][q] = s * vkp + c * vkq;
                }
            }
    }
    for (int i = 0; i < 3; ++i)
        w[i] = a[i][i];
}

} // namespace

QString name(Kind k)
{
    switch (k) {
    case Kind::Liver: return QStringLiteral("fígado");
    case Kind::Spleen: return QStringLiteral("baço");
    case Kind::KidneyRight: return QStringLiteral("rim direito");
    case Kind::KidneyLeft: return QStringLiteral("rim esquerdo");
    }
    return QString();
}

QString title(Kind k)
{
    QString s = name(k);
    if (!s.isEmpty())
        s[0] = s[0].toUpper();
    return s;
}

Defaults defaults(Kind k)
{
    switch (k) {
    case Kind::Liver: return {5, true};
    case Kind::Spleen: return {4, true};
    case Kind::KidneyRight:
    case Kind::KidneyLeft: return {3, false};   // parênquima: o seio renal fica de fora
    }
    return {};
}

Dimensions dimensions(const liver::Segmentation& seg)
{
    Dimensions d;
    if (!seg.vol || seg.mask.empty())
        return d;
    const Volume& vol = *seg.vol;
    size_t total = 0;
    for (const auto& m : seg.mask)
        total += size_t(std::count(m.begin(), m.end(), uint8_t(1)));
    if (total < 4)
        return d;
    // amostragem regular para limitar o custo (até ~300 mil pontos)
    const size_t step = std::max<size_t>(1, total / 300000);
    std::vector<Vec3> pts;
    pts.reserve(total / step + 1);
    size_t idx = 0;
    for (size_t k = 0; k < seg.mask.size(); ++k) {
        const auto& m = seg.mask[k];
        for (size_t i = 0; i < m.size(); ++i)
            if (m[i] && idx++ % step == 0)
                pts.push_back(seg.world(int(k), double(i % vol.nx), double(i / vol.nx)));
    }
    Vec3 c;
    for (const Vec3& p : pts)
        c = c + p;
    c = c * (1.0 / pts.size());
    std::array<std::array<double, 3>, 3> cov{};
    for (const Vec3& p : pts) {
        const double q[3] = {p.x - c.x, p.y - c.y, p.z - c.z};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                cov[i][j] += q[i] * q[j];
    }
    std::array<double, 3> w;
    std::array<std::array<double, 3>, 3> v;
    jacobi(cov, w, v);
    std::array<int, 3> order = {0, 1, 2};
    std::sort(order.begin(), order.end(), [&](int a, int b) { return w[a] > w[b]; });
    double ext[3];
    const Vec3 n = vol.normal.normalized();
    const double gap = vol.z.size() > 1 ? std::abs(vol.z.back() - vol.z.front()) / (vol.z.size() - 1) : 1;
    for (int e = 0; e < 3; ++e) {
        const int col = order[e];
        const Vec3 axis(v[0][col], v[1][col], v[2][col]);
        double lo = 1e300, hi = -1e300;
        for (const Vec3& p : pts) {
            const double t = (p - c).dot(axis);
            lo = std::min(lo, t);
            hi = std::max(hi, t);
        }
        // + tamanho do voxel ao longo do eixo (os pontos são centros de voxel)
        const double voxel = std::abs(axis.dot(vol.row)) * vol.sx + std::abs(axis.dot(vol.col)) * vol.sy +
                             std::abs(axis.dot(n)) * gap;
        ext[e] = hi - lo + voxel;
    }
    d.valid = true;
    d.lengthMm = ext[0];
    d.widthMm = ext[1];
    d.thicknessMm = ext[2];
    return d;
}

double splenicIndex(const Dimensions& d)
{
    return d.valid ? d.lengthMm / 10 * d.widthMm / 10 * d.thicknessMm / 10 : 0;
}

double spleenVolumeFromIndex(double index)
{
    return index > 0 ? 30 + 0.58 * index : 0;
}

bool spleenEnlarged(double volumeMl, const Dimensions& d)
{
    return volumeMl > 314.5 || splenicIndex(d) > 480 || (d.valid && d.lengthMm > 130);
}

QString reportText(Kind k, const liver::Segmentation& seg)
{
    if (!seg.vol)
        return QString();
    const Dimensions d = dimensions(seg);
    const double vol = seg.volumeMl();
    QStringList out;
    QString first = QStringLiteral("%1 (TC): volume %2 mL").arg(title(k), num(vol));
    if (d.valid)
        first += QStringLiteral("; eixos %1 × %2 × %3 cm")
                     .arg(num(d.lengthMm / 10, 1), num(d.widthMm / 10, 1), num(d.thicknessMm / 10, 1));
    out << first;
    if (k == Kind::Spleen && d.valid) {
        const double idx = splenicIndex(d);
        out << QStringLiteral("Índice esplênico %1 cm³ (referência 120 a 480 cm³); volume estimado pelo índice %2 mL")
                   .arg(num(idx), num(spleenVolumeFromIndex(idx)));
        if (spleenEnlarged(vol, d))
            out << QStringLiteral("Dimensões aumentadas, compatível com esplenomegalia.");
        else
            out << QStringLiteral("Dimensões dentro dos limites habituais.");
    }
    out << QStringLiteral("Densidade média %1 HU; faixa %2 a %3 HU.")
               .arg(num(seg.meanValue()), num(seg.params.lo), num(seg.params.hi));
    return out.join('\n');
}

QString kidneySplitText(double rightMl, double leftMl)
{
    if (rightMl <= 0 || leftMl <= 0)
        return QString();
    const double sum = rightMl + leftMl;
    return QStringLiteral("Volume renal total %1 mL; relativo: direito %2%, esquerdo %3%.")
        .arg(num(sum), num(100 * rightMl / sum, 1), num(100 * leftMl / sum, 1));
}

} // namespace organ
