#include "ViewProtocol.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>

namespace protocol {

QString normalize(const QString& s)
{
    const QString d = s.normalized(QString::NormalizationForm_D);
    QString out;
    out.reserve(d.size());
    for (const QChar c : d)
        if (c.category() != QChar::Mark_NonSpacing)
            out.append(c.toLower());
    return out;
}

static QStringList terms(const QString& list)
{
    QStringList out;
    for (const QString& t : list.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString n = normalize(t.trimmed());
        if (!n.isEmpty())
            out << n;
    }
    return out;
}

bool containsAny(const QString& text, const QString& termList)
{
    const QStringList t = terms(termList);
    if (t.isEmpty())
        return true;
    const QString n = normalize(text);
    for (const QString& term : t)
        if (n.contains(term))
            return true;
    return false;
}

QString planeOf(const SeriesInfo& s)
{
    if (!s.hasOrientation)
        return {};
    const Vec3 n = s.normal.length() > 0 ? s.normal.normalized() : s.rowDir.cross(s.colDir).normalized();
    const double ax = std::abs(n.x), ay = std::abs(n.y), az = std::abs(n.z);
    if (std::max({ax, ay, az}) < 0.6)
        return {};
    if (az >= ax && az >= ay)
        return QStringLiteral("axial");
    return ay >= ax ? QStringLiteral("coronal") : QStringLiteral("sagital");
}

int score(const ViewProtocol& p, const StudyInfo& study)
{
    int s = 1;
    if (!p.modality.isEmpty()) {
        if (!study.modalities.contains(p.modality, Qt::CaseInsensitive))
            return -1;
        s += 10;
    }
    if (!terms(p.studyTerms).isEmpty()) {
        QString text = study.studyDescription;
        for (const SeriesPtr& se : study.series)
            text += QLatin1Char(' ') + se->bodyPart;
        if (containsAny(text, p.studyTerms)) {
            s += 20;
        } else {
            QString series;
            for (const SeriesPtr& se : study.series)
                series += QLatin1Char(' ') + se->description;
            if (!containsAny(series, p.studyTerms))
                return -1;
            s += 5;
        }
    }
    return s;
}

int bestFor(const std::vector<ViewProtocol>& list, const StudyInfo& study)
{
    int best = -1, bestScore = 0;
    for (size_t i = 0; i < list.size(); ++i) {
        if (!list[i].autoApply)
            continue;
        const int s = score(list[i], study);
        if (s > bestScore) {
            bestScore = s;
            best = int(i);
        }
    }
    return best;
}

std::vector<SeriesPtr> assign(const ViewProtocol& p, const StudyInfo& study)
{
    const int n = std::max(1, p.rows) * std::max(1, p.cols);
    std::vector<SeriesPtr> out(static_cast<size_t>(n));
    std::vector<bool> used(study.series.size(), false);
    auto isDerived = [](const SeriesPtr& s) { return s->seriesUid.contains(QLatin1Char(':')); };
    // 1ª passada: quadros com regra (termos ou plano)
    for (int i = 0; i < n && i < int(p.cells.size()); ++i) {
        const ProtocolSlot& slot = p.cells[size_t(i)];
        if (terms(slot.seriesTerms).isEmpty() && slot.plane.isEmpty())
            continue;
        int pick = -1;
        for (size_t j = 0; j < study.series.size(); ++j) {
            const SeriesPtr& s = study.series[j];
            if (used[j] || isDerived(s) || !containsAny(s->description, slot.seriesTerms))
                continue;
            if (!slot.plane.isEmpty() && planeOf(*s) != slot.plane)
                continue;
            // entre as candidatas, a com mais imagens (ex.: a série fina em vez do localizador)
            if (pick < 0 || s->images.size() > study.series[size_t(pick)]->images.size())
                pick = int(j);
        }
        if (pick >= 0) {
            out[size_t(i)] = study.series[size_t(pick)];
            used[size_t(pick)] = true;
        }
    }
    // 2ª passada: quadros livres recebem as séries restantes, na ordem do exame; localizadores por último
    if (p.fillRest) {
        auto isScout = [](const SeriesPtr& s) {
            return s->images.size() < 4 || containsAny(s->description, QStringLiteral("localiz;scout;survey;topogram;3plane;3-plane"));
        };
        std::vector<size_t> order;
        for (int pass = 0; pass < 2; ++pass)
            for (size_t j = 0; j < study.series.size(); ++j)
                if (!used[j] && !isDerived(study.series[j]) && isScout(study.series[j]) == (pass == 1))
                    order.push_back(j);
        size_t k = 0;
        for (int i = 0; i < n && k < order.size(); ++i) {
            if (out[size_t(i)])
                continue;
            out[size_t(i)] = study.series[order[k++]];
            used[order[k - 1]] = true;
        }
    }
    return out;
}

ViewProtocol fromScreen(const QString& name, const StudyInfo& study, int rows, int cols,
                        const std::vector<SeriesPtr>& seriesPerViewport)
{
    ViewProtocol p;
    p.name = name;
    p.modality = study.modalities.isEmpty() ? QString() : study.modalities.first();
    p.studyTerms = study.studyDescription.trimmed();
    p.rows = rows;
    p.cols = cols;
    for (int i = 0; i < rows * cols; ++i) {
        ProtocolSlot slot;
        if (i < int(seriesPerViewport.size()) && seriesPerViewport[size_t(i)]) {
            const SeriesPtr& s = seriesPerViewport[size_t(i)];
            slot.seriesTerms = s->description.trimmed();
            slot.plane = planeOf(*s);
        }
        p.cells.push_back(slot);
    }
    return p;
}

std::vector<ViewProtocol> examples()
{
    std::vector<ViewProtocol> out;
    {
        ViewProtocol p;
        p.name = QStringLiteral("RM de crânio");
        p.modality = QStringLiteral("MR");
        p.studyTerms = QStringLiteral("cranio;encefalo;cerebro;brain;head;cabeca");
        p.rows = 2;
        p.cols = 3;
        p.cells = {{QStringLiteral("flair"), QStringLiteral("axial")},
                   {QStringLiteral("t2"), QStringLiteral("axial")},
                   {QStringLiteral("dwi;difus;trace;b1000"), QString()},
                   {QStringLiteral("t1"), QString()},
                   {QStringLiteral("swi;swan;t2*;gre;hemo"), QString()},
                   {QStringLiteral("adc"), QString()}};
        out.push_back(p);
    }
    {
        ViewProtocol p;
        p.name = QStringLiteral("TC de abdome (fases)");
        p.modality = QStringLiteral("CT");
        p.studyTerms = QStringLiteral("abdome;abdomen;abd;pelve;figado");
        p.rows = 2;
        p.cols = 2;
        p.cells = {{QStringLiteral("sem contraste;pre;sc;basal"), QStringLiteral("axial")},
                   {QStringLiteral("arterial;art"), QStringLiteral("axial")},
                   {QStringLiteral("portal;venosa;pv"), QStringLiteral("axial")},
                   {QStringLiteral("tardia;equilibrio;excretora;delay"), QStringLiteral("axial")}};
        out.push_back(p);
    }
    {
        ViewProtocol p;
        p.name = QStringLiteral("TC de tórax");
        p.modality = QStringLiteral("CT");
        p.studyTerms = QStringLiteral("torax;thorax;chest;pulm");
        p.rows = 1;
        p.cols = 2;
        p.cells = {{QStringLiteral("pulm;lung;parenq"), QStringLiteral("axial")},
                   {QStringLiteral("medi;partes moles;mole;soft"), QStringLiteral("axial")}};
        out.push_back(p);
    }
    return out;
}

QString toJson(const std::vector<ViewProtocol>& list)
{
    QJsonArray arr;
    for (const ViewProtocol& p : list) {
        QJsonObject o;
        o[QStringLiteral("nome")] = p.name;
        o[QStringLiteral("modalidade")] = p.modality;
        o[QStringLiteral("termosEstudo")] = p.studyTerms;
        o[QStringLiteral("linhas")] = p.rows;
        o[QStringLiteral("colunas")] = p.cols;
        o[QStringLiteral("completar")] = p.fillRest;
        o[QStringLiteral("automatico")] = p.autoApply;
        QJsonArray cells;
        for (const ProtocolSlot& s : p.cells)
            cells.append(QJsonObject{{QStringLiteral("termos"), s.seriesTerms}, {QStringLiteral("plano"), s.plane}});
        o[QStringLiteral("quadros")] = cells;
        arr.append(o);
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

std::vector<ViewProtocol> fromJson(const QString& json)
{
    std::vector<ViewProtocol> out;
    const QJsonArray arr = QJsonDocument::fromJson(json.toUtf8()).array();
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        ViewProtocol p;
        p.name = o.value(QStringLiteral("nome")).toString();
        p.modality = o.value(QStringLiteral("modalidade")).toString();
        p.studyTerms = o.value(QStringLiteral("termosEstudo")).toString();
        p.rows = std::clamp(o.value(QStringLiteral("linhas")).toInt(1), 1, 6);
        p.cols = std::clamp(o.value(QStringLiteral("colunas")).toInt(1), 1, 8);
        p.fillRest = o.value(QStringLiteral("completar")).toBool(true);
        p.autoApply = o.value(QStringLiteral("automatico")).toBool(true);
        for (const QJsonValue& s : o.value(QStringLiteral("quadros")).toArray())
            p.cells.push_back({s.toObject().value(QStringLiteral("termos")).toString(),
                               s.toObject().value(QStringLiteral("plano")).toString()});
        p.cells.resize(size_t(p.rows * p.cols));
        out.push_back(p);
    }
    return out;
}

} // namespace protocol
