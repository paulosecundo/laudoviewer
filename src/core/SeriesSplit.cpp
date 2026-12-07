#include "SeriesSplit.h"
#include "DicomIndexer.h"
#include <QLocale>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <map>

namespace seriessplit {

namespace {

QString num(double v)
{
    QLocale br(QLocale::Portuguese, QLocale::Brazil);
    br.setNumberOptions(QLocale::OmitGroupSeparator);
    return br.toString(v, 'f', std::abs(v - std::round(v)) < 1e-6 ? 0 : (std::abs(v * 10 - std::round(v * 10)) < 1e-6 ? 1 : 2));
}

Vec3 normalOf(const ImageRef& r)
{
    return r.rowDir.cross(r.colDir).normalized();
}

QString planeLabel(const Vec3& n)
{
    const double ax = std::abs(n.x), ay = std::abs(n.y), az = std::abs(n.z);
    if (std::max({ax, ay, az}) < 0.8)
        return QStringLiteral("oblíquo");
    if (az >= ax && az >= ay)
        return QStringLiteral("axial");
    return ay >= ax ? QStringLiteral("coronal") : QStringLiteral("sagital");
}

// Parte útil do ImageType: do 3º valor em diante (o 1º/2º são ORIGINAL/DERIVED e PRIMARY/SECONDARY)
QString typeKey(const QString& imageType)
{
    QStringList v = imageType.split(QLatin1Char('\\'));
    for (QString& t : v)
        t = t.trimmed().toUpper();
    return v.mid(2).join(QLatin1Char('\\'));
}

struct Group {
    QString label;
    double order = 0;
    std::vector<ImageRef> images;
};

std::vector<Group> groupBy(const SeriesInfo& s, Criterion c)
{
    std::map<QString, Group> groups;
    auto add = [&](const QString& key, const QString& label, double order, const ImageRef& r) {
        Group& g = groups[key];
        if (g.images.empty()) {
            g.label = label;
            g.order = order;
        }
        g.images.push_back(r);
    };
    switch (c) {
    case Criterion::Orientation:
        for (const ImageRef& r : s.images) {
            if (!r.hasOrientation)
                return {};
            const Vec3 n = normalOf(r);
            const QString key = QStringLiteral("%1,%2,%3").arg(std::lround(n.x * 20)).arg(std::lround(n.y * 20)).arg(std::lround(n.z * 20));
            const QString label = planeLabel(n);
            const double order = label == QLatin1String("axial") ? 0 : label == QLatin1String("coronal") ? 1 : label == QLatin1String("sagital") ? 2 : 3;
            add(key, label, order, r);
        }
        break;
    case Criterion::BValue:
        for (const ImageRef& r : s.images) {
            if (r.bValue < 0)
                return {};
            add(QString::number(std::llround(r.bValue)), QStringLiteral("b = %1").arg(num(r.bValue)), r.bValue, r);
        }
        break;
    case Criterion::ImageType:
        for (const ImageRef& r : s.images) {
            const QString key = typeKey(r.imageType);
            QString label = imageTypeLabel(r.imageType);
            if (label.isEmpty())
                label = key.isEmpty() ? QStringLiteral("sem tipo") : key.toLower();
            add(key, label, 0, r);
        }
        break;
    case Criterion::EchoTime:
        for (const ImageRef& r : s.images) {
            if (r.echoTime < 0)
                return {};
            add(QString::number(std::llround(r.echoTime * 100)), QStringLiteral("TE %1 ms").arg(num(r.echoTime)), r.echoTime, r);
        }
        break;
    case Criterion::Temporal:
        for (const ImageRef& r : s.images) {
            if (r.temporalIndex <= 0)
                return {};
            add(QString::number(r.temporalIndex), QStringLiteral("fase %1").arg(r.temporalIndex), r.temporalIndex, r);
        }
        break;
    case Criterion::Repetition: {
        // n-ésima imagem em cada posição (ordem: horário, número da imagem)
        std::map<long long, std::vector<const ImageRef*>> byPos;
        for (const ImageRef& r : s.images) {
            if (!r.hasPosition)
                return {};
            const Vec3 n = s.hasOrientation ? s.normal : Vec3(0, 0, 1);
            byPos[std::llround(r.position.dot(n) * 100)].push_back(&r);
        }
        if (byPos.size() < 2)
            return {};
        for (auto& kv : byPos) {
            auto& v = kv.second;
            std::stable_sort(v.begin(), v.end(), [](const ImageRef* a, const ImageRef* b) {
                if (a->acquisitionTime != b->acquisitionTime)
                    return a->acquisitionTime < b->acquisitionTime;
                if (a->instanceNumber != b->instanceNumber)
                    return a->instanceNumber < b->instanceNumber;
                return a->frame < b->frame;
            });
            for (size_t k = 0; k < v.size(); ++k)
                add(QStringLiteral("%1").arg(k, 4, 10, QLatin1Char('0')), QStringLiteral("repetição %1").arg(k + 1), double(k), *v[k]);
        }
        break;
    }
    case Criterion::Auto:
        return {};
    }
    std::vector<Group> out;
    for (auto& kv : groups)
        out.push_back(std::move(kv.second));
    std::stable_sort(out.begin(), out.end(), [](const Group& a, const Group& b) { return a.order < b.order; });
    // cada imagem num grupo próprio não é separar sequências (exceto planos: localizador com uma imagem por plano)
    if (out.size() < 2 || (c != Criterion::Orientation && out.size() == s.images.size()))
        return {};
    return out;
}

const Criterion kOrder[] = {Criterion::Orientation, Criterion::BValue,   Criterion::ImageType,
                            Criterion::EchoTime,    Criterion::Temporal, Criterion::Repetition};

} // namespace

QString criterionName(Criterion c)
{
    switch (c) {
    case Criterion::Auto: return QStringLiteral("automático");
    case Criterion::Orientation: return QStringLiteral("plano");
    case Criterion::BValue: return QStringLiteral("valor de b");
    case Criterion::ImageType: return QStringLiteral("tipo de imagem");
    case Criterion::EchoTime: return QStringLiteral("tempo de eco (TE)");
    case Criterion::Temporal: return QStringLiteral("fase dinâmica");
    case Criterion::Repetition: return QStringLiteral("repetição na mesma posição");
    }
    return {};
}

QString imageTypeLabel(const QString& imageType)
{
    const QStringList v = typeKey(imageType).split(QLatin1Char('\\'), Qt::SkipEmptyParts);
    QStringList out;
    for (const QString& t : v) {
        if (t == QLatin1String("IN_PHASE") || t == QLatin1String("IN") || t == QLatin1String("IP"))
            out << QStringLiteral("em fase");
        else if (t == QLatin1String("OUT_PHASE") || t == QLatin1String("OUT") || t == QLatin1String("OP") || t == QLatin1String("OPP"))
            out << QStringLiteral("fora de fase");
        else if (t == QLatin1String("WATER") || t == QLatin1String("W"))
            out << QStringLiteral("água");
        else if (t == QLatin1String("FAT") || t == QLatin1String("F"))
            out << QStringLiteral("gordura");
        else if (t == QLatin1String("P") || t == QLatin1String("PHASE"))
            out << QStringLiteral("fase (mapa)");
        else if (t == QLatin1String("ADC"))
            out << QStringLiteral("ADC");
        else if (t == QLatin1String("TRACEW") || t == QLatin1String("TRACE"))
            out << QStringLiteral("traço");
        else if (t == QLatin1String("EADC"))
            out << QStringLiteral("eADC");
        else if (t == QLatin1String("SUB"))
            out << QStringLiteral("subtração");
        else if (t == QLatin1String("MIP"))
            out << QStringLiteral("MIP");
    }
    out.removeDuplicates();
    return out.join(QLatin1Char(' '));
}

QVector<Criterion> available(const SeriesInfo& s)
{
    QVector<Criterion> out;
    for (Criterion c : kOrder)
        if (!groupBy(s, c).empty())
            out << c;
    return out;
}

std::vector<SeriesPtr> split(const SeriesInfo& s, Criterion c, Criterion* used)
{
    std::vector<Group> groups;
    Criterion applied = c;
    if (c == Criterion::Auto) {
        for (Criterion k : kOrder) {
            groups = groupBy(s, k);
            if (!groups.empty()) {
                applied = k;
                break;
            }
        }
    } else {
        groups = groupBy(s, c);
    }
    std::vector<SeriesPtr> out;
    if (groups.empty())
        return out;
    QHash<QString, int> repeats;
    for (size_t k = 0; k < groups.size(); ++k) {
        auto sub = std::make_shared<SeriesInfo>(s);
        sub->images = groups[k].images;
        sub->seriesUid = QStringLiteral("%1.s%2%3").arg(s.seriesUid).arg(QLatin1Char("obtefr"[int(applied) - 1])).arg(k + 1);
        QString label = groups[k].label;
        const int n = ++repeats[label];
        if (n > 1)
            label += QStringLiteral(" (%1)").arg(n);
        sub->description = s.description.isEmpty() ? label : QStringLiteral("%1 (%2)").arg(s.description, label);
        const ImageRef& first = sub->images.front();
        if (first.hasOrientation) {   // a orientação do próprio grupo (localizador em 3 planos)
            sub->hasOrientation = true;
            sub->rowDir = first.rowDir;
            sub->colDir = first.colDir;
            sub->normal = normalOf(first);
        }
        DicomIndexer::sortSeries(*sub);
        out.push_back(sub);
    }
    if (used)
        *used = applied;
    return out;
}

} // namespace seriessplit
