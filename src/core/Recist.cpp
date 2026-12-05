#include "Recist.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

namespace recist {

namespace {
QString num(double v, int prec = 1)
{
    return QLocale(QLocale::Portuguese, QLocale::Brazil).toString(v, 'f', prec);
}

QString dateBr(const QString& yyyymmdd)
{
    const QDate d = QDate::fromString(yyyymmdd, QStringLiteral("yyyyMMdd"));
    return d.isValid() ? d.toString(QStringLiteral("dd/MM/yyyy")) : yyyymmdd;
}

QString signedPct(double v)
{
    return (v > 0 ? QStringLiteral("+") : QString()) + num(v, 1) + QStringLiteral("%");
}
} // namespace

int Tracking::addLesion(const QString& location, bool lymphNode)
{
    int id = 1;
    for (const Lesion& l : lesions)
        id = std::max(id, l.id + 1);
    Lesion l;
    l.id = id;
    l.name = QStringLiteral("Lesão %1").arg(id);
    l.location = location;
    l.lymphNode = lymphNode;
    lesions.push_back(l);
    return id;
}

void Tracking::removeLesion(int id)
{
    lesions.erase(std::remove_if(lesions.begin(), lesions.end(), [id](const Lesion& l) { return l.id == id; }), lesions.end());
    for (Exam& e : exams)
        e.diameters.erase(id);
}

void Tracking::sortExams()
{
    std::stable_sort(exams.begin(), exams.end(), [](const Exam& a, const Exam& b) { return a.date < b.date; });
}

int Tracking::examIndex(const QString& studyUid) const
{
    for (int i = 0; i < int(exams.size()); ++i)
        if (exams[size_t(i)].studyUid == studyUid)
            return i;
    return -1;
}

Exam& Tracking::examFor(const QString& studyUid, const QString& date)
{
    int i = examIndex(studyUid);
    if (i < 0) {
        Exam e;
        e.studyUid = studyUid;
        e.date = date;
        exams.push_back(e);
        sortExams();
        i = examIndex(studyUid);
    }
    return exams[size_t(i)];
}

static bool allMeasured(const Tracking& t, const Exam& e, double* sum)
{
    *sum = 0;
    bool all = !t.lesions.empty();
    for (const Lesion& l : t.lesions) {
        const auto it = e.diameters.find(l.id);
        if (it == e.diameters.end())
            all = false;
        else
            *sum += it->second;
    }
    return all;
}

Evaluation evaluate(const Tracking& t, int index)
{
    Evaluation ev;
    if (index < 0 || index >= int(t.exams.size()))
        return ev;
    const Exam& e = t.exams[size_t(index)];
    ev.complete = allMeasured(t, e, &ev.sum);
    double base = 0;
    const bool baseOk = allMeasured(t, t.exams.front(), &base);
    ev.baselineSum = base;
    if (index == 0) {
        ev.target = ev.overall = Response::Baseline;
        ev.nadir = ev.sum;
        ev.explanation = ev.complete ? QStringLiteral("Exame basal: soma de %1 mm.").arg(num(ev.sum))
                                     : QStringLiteral("Exame basal: faltam lesões-alvo a medir.");
        return ev;
    }
    // nadir: menor soma dos exames anteriores (inclui o basal)
    ev.nadir = base;
    for (int i = 0; i < index; ++i) {
        double s = 0;
        if (allMeasured(t, t.exams[size_t(i)], &s))
            ev.nadir = std::min(ev.nadir, s);
    }
    ev.changeFromBaseline = baseOk && base > 0 ? 100.0 * (ev.sum - base) / base : 0;
    ev.changeFromNadir = ev.nadir > 0 ? 100.0 * (ev.sum - ev.nadir) / ev.nadir : (ev.sum > 0 ? 100.0 : 0);

    // resposta das lesões-alvo
    QStringList why;
    if (!ev.complete || !baseOk) {
        ev.target = Response::NE;
        why << QStringLiteral("lesões-alvo sem medida neste exame ou no basal");
    } else {
        bool allGone = true;
        for (const Lesion& l : t.lesions) {
            const double d = e.diameters.at(l.id);
            if (l.lymphNode ? d >= 10.0 : d > 0.0)
                allGone = false;
        }
        const bool pd = ev.sum >= ev.nadir * 1.2 - 1e-9 && ev.sum - ev.nadir >= 5.0 - 1e-9;
        if (pd) {
            ev.target = Response::PD;
            why << QStringLiteral("soma %1% acima do nadir (%2 mm), com aumento absoluto de %3 mm")
                       .arg(num(ev.changeFromNadir, 1), num(ev.nadir), num(ev.sum - ev.nadir));
        } else if (allGone) {
            ev.target = Response::CR;
            why << (t.criteria == Criteria::mRecist ? QStringLiteral("desaparecimento do realce arterial intratumoral em todas as lesões-alvo")
                                                    : QStringLiteral("desaparecimento das lesões-alvo (linfonodos < 10 mm no eixo curto)"));
        } else if (ev.sum <= base * 0.7 + 1e-9) {
            ev.target = Response::PR;
            why << QStringLiteral("redução de %1% da soma em relação ao basal").arg(num(-ev.changeFromBaseline, 1));
        } else {
            ev.target = Response::SD;
            why << QStringLiteral("variação da soma sem critério de resposta parcial nem de progressão");
        }
    }
    // resposta global (lesões não-alvo e lesões novas)
    if (e.newLesion) {
        ev.overall = Response::PD;
        why << QStringLiteral("lesão nova");
    } else if (e.nonTarget == NonTarget::Progression) {
        ev.overall = Response::PD;
        why << QStringLiteral("progressão inequívoca das lesões não-alvo");
    } else if (ev.target == Response::PD) {
        ev.overall = Response::PD;
    } else if (ev.target == Response::CR) {
        if (e.nonTarget == NonTarget::None || e.nonTarget == NonTarget::Absent) {
            ev.overall = Response::CR;
        } else if (e.nonTarget == NonTarget::NotEvaluated) {
            ev.overall = Response::PR;
            why << QStringLiteral("lesões não-alvo não avaliadas");
        } else {
            ev.overall = Response::PR;
            why << QStringLiteral("lesões não-alvo ainda presentes");
        }
    } else if (ev.target == Response::PR) {
        ev.overall = Response::PR;
    } else if (ev.target == Response::SD) {
        ev.overall = Response::SD;
    } else {
        ev.overall = Response::NE;
    }
    ev.explanation = why.join(QStringLiteral("; ")) + QLatin1Char('.');
    ev.explanation[0] = ev.explanation[0].toUpper();
    return ev;
}

QString responseName(Response r)
{
    switch (r) {
    case Response::Baseline: return QStringLiteral("Exame basal");
    case Response::CR: return QStringLiteral("Resposta completa (RC)");
    case Response::PR: return QStringLiteral("Resposta parcial (RP)");
    case Response::SD: return QStringLiteral("Doença estável (DE)");
    case Response::PD: return QStringLiteral("Doença em progressão (DP)");
    case Response::NE: return QStringLiteral("Não avaliável (NA)");
    }
    return {};
}

QString responseShort(Response r)
{
    switch (r) {
    case Response::Baseline: return QStringLiteral("Basal");
    case Response::CR: return QStringLiteral("RC");
    case Response::PR: return QStringLiteral("RP");
    case Response::SD: return QStringLiteral("DE");
    case Response::PD: return QStringLiteral("DP");
    case Response::NE: return QStringLiteral("NA");
    }
    return {};
}

QString criteriaName(Criteria c)
{
    return c == Criteria::mRecist ? QStringLiteral("mRECIST") : QStringLiteral("RECIST 1.1");
}

QString nonTargetName(NonTarget n)
{
    switch (n) {
    case NonTarget::None: return QStringLiteral("Sem lesões não-alvo");
    case NonTarget::Present: return QStringLiteral("Presentes, sem progressão");
    case NonTarget::Absent: return QStringLiteral("Desapareceram");
    case NonTarget::Progression: return QStringLiteral("Progressão inequívoca");
    case NonTarget::NotEvaluated: return QStringLiteral("Não avaliadas");
    }
    return {};
}

QString reportText(const Tracking& t, int index)
{
    if (index < 0 || index >= int(t.exams.size()) || t.lesions.empty())
        return {};
    const Exam& e = t.exams[size_t(index)];
    const Exam& b = t.exams.front();
    const Evaluation ev = evaluate(t, index);
    QStringList out;
    out << QStringLiteral("AVALIAÇÃO DE RESPOSTA (%1):").arg(criteriaName(t.criteria));
    if (index > 0)
        out << QStringLiteral("Comparação com o exame basal de %1.").arg(dateBr(b.date));
    for (const Lesion& l : t.lesions) {
        const QString what = l.lymphNode ? QStringLiteral(" (linfonodo, eixo curto)") : QString();
        QString line = QStringLiteral("- %1%2%3: ").arg(l.name, l.location.isEmpty() ? QString() : QStringLiteral(", ") + l.location, what);
        const auto now = e.diameters.find(l.id), base = b.diameters.find(l.id);
        if (index > 0 && base != b.diameters.end())
            line += num(base->second) + QStringLiteral(" mm → ");
        line += now != e.diameters.end() ? num(now->second) + QStringLiteral(" mm") : QStringLiteral("não medida");
        out << line;
    }
    if (index == 0) {
        out << QStringLiteral("Soma dos diâmetros das lesões-alvo: %1 mm (basal).").arg(num(ev.sum));
    } else {
        out << QStringLiteral("Soma dos diâmetros: %1 mm (basal %2 mm, %3; nadir %4 mm, %5).")
                   .arg(num(ev.sum), num(ev.baselineSum), signedPct(ev.changeFromBaseline), num(ev.nadir),
                        signedPct(ev.changeFromNadir));
        if (e.nonTarget != NonTarget::None)
            out << QStringLiteral("Lesões não-alvo: %1.").arg(nonTargetName(e.nonTarget).toLower());
        out << (e.newLesion ? QStringLiteral("Lesão nova: sim.") : QStringLiteral("Sem lesões novas."));
        out << QStringLiteral("Resposta: %1.").arg(responseName(ev.overall).toLower());
    }
    return out.join(QLatin1Char('\n'));
}

QString warnings(const Tracking& t)
{
    QStringList w;
    if (t.lesions.size() > 5)
        w << QStringLiteral("Mais de 5 lesões-alvo (RECIST 1.1: até 5, no máximo 2 por órgão).");
    std::map<QString, int> perOrgan;
    for (const Lesion& l : t.lesions) {
        const QString organ = l.location.section(QLatin1Char(','), 0, 0).trimmed().toLower();
        if (!organ.isEmpty() && ++perOrgan[organ] == 3)
            w << QStringLiteral("Mais de 2 lesões-alvo em \"%1\".").arg(organ);
    }
    if (!t.exams.empty())
        for (const Lesion& l : t.lesions) {
            const auto it = t.exams.front().diameters.find(l.id);
            if (it == t.exams.front().diameters.end())
                continue;
            if (l.lymphNode && it->second < 15)
                w << QStringLiteral("%1: linfonodo-alvo precisa de eixo curto ≥ 15 mm no basal.").arg(l.name);
            else if (!l.lymphNode && it->second < 10)
                w << QStringLiteral("%1: lesão-alvo precisa de ≥ 10 mm no basal.").arg(l.name);
        }
    return w.join(QLatin1Char('\n'));
}

// ---------------------------------------------------------------- gravação

QString storagePath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("recist.json"));
}

static QJsonObject readAll()
{
    QFile f(storagePath());
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

Tracking load(const QString& key)
{
    Tracking t;
    t.patientKey = key;
    const QJsonObject o = readAll().value(key).toObject();
    if (o.isEmpty())
        return t;
    t.patientName = o.value(QStringLiteral("paciente")).toString();
    t.criteria = o.value(QStringLiteral("criterio")).toString() == QLatin1String("mRECIST") ? Criteria::mRecist : Criteria::Recist11;
    for (const QJsonValue& v : o.value(QStringLiteral("lesoes")).toArray()) {
        const QJsonObject l = v.toObject();
        t.lesions.push_back({l.value(QStringLiteral("id")).toInt(), l.value(QStringLiteral("nome")).toString(),
                             l.value(QStringLiteral("local")).toString(), l.value(QStringLiteral("linfonodo")).toBool()});
    }
    for (const QJsonValue& v : o.value(QStringLiteral("exames")).toArray()) {
        const QJsonObject x = v.toObject();
        Exam e;
        e.studyUid = x.value(QStringLiteral("uid")).toString();
        e.date = x.value(QStringLiteral("data")).toString();
        e.nonTarget = NonTarget(std::clamp(x.value(QStringLiteral("naoAlvo")).toInt(), 0, 4));
        e.newLesion = x.value(QStringLiteral("lesaoNova")).toBool();
        const QJsonObject d = x.value(QStringLiteral("diametros")).toObject();
        for (auto it = d.begin(); it != d.end(); ++it)
            e.diameters[it.key().toInt()] = it.value().toDouble();
        t.exams.push_back(e);
    }
    t.sortExams();
    return t;
}

void save(const Tracking& t)
{
    if (t.patientKey.isEmpty())
        return;
    QJsonObject root = readAll();
    QJsonArray lesions, exams;
    for (const Lesion& l : t.lesions)
        lesions.append(QJsonObject{{QStringLiteral("id"), l.id}, {QStringLiteral("nome"), l.name},
                                   {QStringLiteral("local"), l.location}, {QStringLiteral("linfonodo"), l.lymphNode}});
    for (const Exam& e : t.exams) {
        QJsonObject d;
        for (const auto& [id, mm] : e.diameters)
            d[QString::number(id)] = mm;
        exams.append(QJsonObject{{QStringLiteral("uid"), e.studyUid}, {QStringLiteral("data"), e.date},
                                 {QStringLiteral("naoAlvo"), int(e.nonTarget)}, {QStringLiteral("lesaoNova"), e.newLesion},
                                 {QStringLiteral("diametros"), d}});
    }
    root[t.patientKey] = QJsonObject{{QStringLiteral("paciente"), t.patientName},
                                     {QStringLiteral("criterio"), criteriaName(t.criteria) == QLatin1String("mRECIST") ? QStringLiteral("mRECIST") : QStringLiteral("RECIST")},
                                     {QStringLiteral("lesoes"), lesions},
                                     {QStringLiteral("exames"), exams}};
    QDir().mkpath(QFileInfo(storagePath()).absolutePath());
    QSaveFile f(storagePath());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

void remove(const QString& key)
{
    QJsonObject root = readAll();
    root.remove(key);
    QSaveFile f(storagePath());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

} // namespace recist
