#include "ViewProtocol.h"
#include "Mpr.h"
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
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

namespace {

// Palavras sem valor para reconhecer a série (plano, unidades, artigos, modalidade)
const QSet<QString>& stopWords()
{
    static const QSet<QString> s = {
        QStringLiteral("ax"), QStringLiteral("axi"), QStringLiteral("axl"), QStringLiteral("axial"), QStringLiteral("tra"),
        QStringLiteral("tran"), QStringLiteral("trans"), QStringLiteral("transv"), QStringLiteral("transversal"),
        QStringLiteral("transverse"), QStringLiteral("cor"), QStringLiteral("coro"), QStringLiteral("coronal"),
        QStringLiteral("sag"), QStringLiteral("sagital"), QStringLiteral("sagittal"), QStringLiteral("mm"),
        QStringLiteral("de"), QStringLiteral("do"), QStringLiteral("da"), QStringLiteral("dos"), QStringLiteral("das"),
        QStringLiteral("com"), QStringLiteral("sem"), QStringLiteral("the"), QStringLiteral("of"), QStringLiteral("and"),
        QStringLiteral("with"), QStringLiteral("serie"), QStringLiteral("series"), QStringLiteral("seq"),
        QStringLiteral("imagem"), QStringLiteral("imagens"), QStringLiteral("rm"), QStringLiteral("tc"),
        QStringLiteral("ct"), QStringLiteral("mr"), QStringLiteral("mri")};
    return s;
}

// Palavras que definem a sequência, a fase ou o filtro: pesam mais na semelhança
const QSet<QString>& keyWords()
{
    static const QSet<QString> s = {
        QStringLiteral("t1"), QStringLiteral("t2"), QStringLiteral("t2*"), QStringLiteral("pd"), QStringLiteral("dp"),
        QStringLiteral("flair"), QStringLiteral("stir"), QStringLiteral("dwi"), QStringLiteral("adc"), QStringLiteral("swi"),
        QStringLiteral("swan"), QStringLiteral("gre"), QStringLiteral("tof"), QStringLiteral("pos"), QStringLiteral("pre"),
        QStringLiteral("gd"), QStringLiteral("c+"), QStringLiteral("fs"), QStringLiteral("fatsat"), QStringLiteral("spair"),
        QStringLiteral("dixon"), QStringLiteral("arterial"), QStringLiteral("portal"), QStringLiteral("venosa"),
        QStringLiteral("venoso"), QStringLiteral("tardia"), QStringLiteral("tardio"), QStringLiteral("equilibrio"),
        QStringLiteral("pulmao"), QStringLiteral("pulmonar"), QStringLiteral("lung"), QStringLiteral("mediastino"),
        QStringLiteral("osso"), QStringLiteral("ossea"), QStringLiteral("bone"), QStringLiteral("mip"),
        QStringLiteral("minip"), QStringLiteral("difusao"), QStringLiteral("perfusao"), QStringLiteral("dce"),
        QStringLiteral("dsc"), QStringLiteral("space"), QStringLiteral("cube"), QStringLiteral("vibe"),
        QStringLiteral("mprage"), QStringLiteral("spgr"), QStringLiteral("bravo"), QStringLiteral("in"),
        QStringLiteral("out"), QStringLiteral("opp"), QStringLiteral("mapa"), QStringLiteral("map")};
    return s;
}

double weight(const QString& t)
{
    return keyWords().contains(t) ? 3.0 : 1.0;
}

double weightedJaccard(const QStringList& a, const QStringList& b)
{
    const QSet<QString> sa(a.begin(), a.end()), sb(b.begin(), b.end());
    double inter = 0, uni = 0;
    for (const QString& t : sa | sb) {
        uni += weight(t);
        if (sa.contains(t) && sb.contains(t))
            inter += weight(t);
    }
    return uni > 0 ? inter / uni : 0;
}

QString num(double v)
{
    QLocale br(QLocale::Portuguese, QLocale::Brazil);
    br.setNumberOptions(QLocale::OmitGroupSeparator);
    return br.toString(v, 'f', v == std::floor(v) ? 0 : 1);
}

} // namespace

QStringList keywords(const QString& description)
{
    static const QRegularExpression split(QStringLiteral("[^a-z0-9*+]+"));
    static const QRegularExpression number(QStringLiteral("^[0-9]+([.,][0-9]+)?(mm|cm|ms|s)?$"));
    QStringList out;
    for (const QString& t : normalize(description).split(split, Qt::SkipEmptyParts)) {
        if (stopWords().contains(t) || number.match(t).hasMatch())
            continue;
        if (t.size() < 2 && !keyWords().contains(t))
            continue;
        if (!out.contains(t))
            out << t;
    }
    return out;
}

double similarity(const QString& description, const QString& termList)
{
    const QStringList d = keywords(description);
    double best = 0;
    for (const QString& t : termList.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QStringList k = keywords(t);
        if (!k.isEmpty())
            best = std::max(best, weightedJaccard(d, k));
    }
    return best;
}

QString studyKeywords(const QString& studyDescription)
{
    static const QSet<QString> generic = {
        QStringLiteral("tomografia"), QStringLiteral("ressonancia"), QStringLiteral("magnetica"),
        QStringLiteral("computadorizada"), QStringLiteral("computada"), QStringLiteral("exame"), QStringLiteral("estudo"),
        QStringLiteral("rotina"), QStringLiteral("protocolo"), QStringLiteral("contraste"), QStringLiteral("total"),
        QStringLiteral("simples"), QStringLiteral("completo"), QStringLiteral("completa"), QStringLiteral("pos"),
        QStringLiteral("pre"), QStringLiteral("c+"), QStringLiteral("gd"), QStringLiteral("ev"), QStringLiteral("iv")};
    QStringList out;
    for (const QString& t : keywords(studyDescription))
        if (!generic.contains(t) && t.size() >= 3)
            out << t;
    return out.join(QLatin1Char(';'));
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
            const QString n = normalize(text);
            for (const QString& t : terms(p.studyTerms))   // mais termos em comum: protocolo mais específico
                if (n.contains(t))
                    s += 1;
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
        if (s > 0 && s >= bestScore) {   // empate: o mais recente (o criado pelo usuário vence o exemplo)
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
    // 1ª passada: quadros com regra (termos ou plano). Todas as combinações quadro × série recebem uma nota e as
    // melhores são escolhidas primeiro: termo exato > descrição parecida; entre iguais, a série com mais imagens
    // (ex.: a fina em vez do localizador)
    struct Candidate {
        int slot;
        size_t series;
        double score;
    };
    std::vector<Candidate> cands;
    for (int i = 0; i < n && i < int(p.cells.size()); ++i) {
        const ProtocolSlot& slot = p.cells[size_t(i)];
        const bool hasTerms = !terms(slot.seriesTerms).isEmpty();
        if ((!hasTerms && slot.plane.isEmpty()) || slot.repeatOf >= 0)
            continue;
        for (size_t j = 0; j < study.series.size(); ++j) {
            const SeriesPtr& s = study.series[j];
            if (isDerived(s))
                continue;
            if (!slot.plane.isEmpty() && planeOf(*s) != slot.plane)
                continue;
            double score = 1;
            if (hasTerms) {
                const double sim = similarity(s->description, slot.seriesTerms);
                if (containsAny(s->description, slot.seriesTerms))
                    score = 2 + 0.5 * sim;
                else if (sim >= 0.5)
                    score = sim;
                else
                    continue;
            }
            score += std::min<double>(double(s->images.size()), 5000) * 1e-7;
            cands.push_back({i, j, score});
        }
    }
    std::stable_sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
    for (const Candidate& c : cands) {
        if (out[size_t(c.slot)])
            continue;
        // a mesma série pode ir para vários quadros com reconstrução (axial, coronal e sagital da mesma TC)
        const bool recon = p.cells[size_t(c.slot)].reconPlane >= 0;
        if (!recon && used[c.series])
            continue;
        out[size_t(c.slot)] = study.series[c.series];
        if (!recon)
            used[c.series] = true;
    }
    for (int i = 0; i < n && i < int(p.cells.size()); ++i) {   // quadros que repetem a série de outro
        const int r = p.cells[size_t(i)].repeatOf;
        if (r >= 0 && r < n && r != i && p.cells[size_t(r)].repeatOf < 0)
            out[size_t(i)] = out[size_t(r)];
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
                        const std::vector<ScreenCell>& cells)
{
    ViewProtocol p;
    p.name = name;
    p.modality = study.modalities.isEmpty() ? QString() : study.modalities.first();
    p.studyTerms = studyKeywords(study.studyDescription);
    if (p.studyTerms.isEmpty())   // sem descrição do estudo: a região (BodyPart)
        for (const SeriesPtr& s : study.series)
            if (!s->bodyPart.trimmed().isEmpty()) {
                p.studyTerms = studyKeywords(s->bodyPart);
                break;
            }
    p.rows = rows;
    p.cols = cols;
    for (int i = 0; i < rows * cols; ++i) {
        ProtocolSlot slot;
        if (i < int(cells.size()) && cells[size_t(i)].series) {
            const ScreenCell& c = cells[size_t(i)];
            slot.seriesTerms = c.series->description.trimmed();
            slot.plane = planeOf(*c.series);
            for (int k = 0; k < i && slot.reconPlane < 0; ++k)   // mesma série já num quadro anterior (sem reconstrução)
                if (cells[size_t(k)].series == c.series && cells[size_t(k)].reconPlane < 0 && c.reconPlane < 0
                    && p.cells[size_t(k)].repeatOf < 0) {
                    slot.repeatOf = k;
                    break;
                }
            slot.reconPlane = c.reconPlane;
            slot.reconMode = c.reconMode;
            slot.reconThickness = c.reconThickness;
            slot.hasWindow = c.hasWindow;
            slot.windowCenter = c.windowCenter;
            slot.windowWidth = c.windowWidth;
        }
        p.cells.push_back(slot);
    }
    return p;
}

ViewProtocol fromScreen(const QString& name, const StudyInfo& study, int rows, int cols,
                        const std::vector<SeriesPtr>& seriesPerViewport)
{
    std::vector<ScreenCell> cells;
    for (const SeriesPtr& s : seriesPerViewport) {
        ScreenCell c;
        c.series = s;
        cells.push_back(c);
    }
    return fromScreen(name, study, rows, cols, cells);
}

QString describeExtras(const ProtocolSlot& slot)
{
    QStringList out;
    if (slot.reconPlane >= 0) {
        QString r = QStringLiteral("reconstrução ") + mpr::planeName(mpr::Plane(slot.reconPlane));
        if (slot.reconThickness > 0)
            r += QStringLiteral(" %1 %2 mm").arg(mpr::modeName(mpr::Mode(slot.reconMode)), num(slot.reconThickness));
        out << r;
    }
    if (slot.hasWindow)
        out << QStringLiteral("janela %1/%2").arg(num(slot.windowCenter), num(slot.windowWidth));
    return out.join(QStringLiteral("; "));
}

QString describeSlot(const ProtocolSlot& slot)
{
    QString t = slot.seriesTerms.trimmed().isEmpty() ? QStringLiteral("qualquer série") : slot.seriesTerms.trimmed();
    if (!slot.plane.isEmpty())
        t += QStringLiteral(" (%1)").arg(slot.plane);
    if (slot.repeatOf >= 0)
        t = QStringLiteral("mesma série do quadro %1").arg(slot.repeatOf + 1);
    const QString extra = describeExtras(slot);
    if (!extra.isEmpty())
        t += QStringLiteral(" → ") + extra;
    return t;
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
        for (const ProtocolSlot& s : p.cells) {
            QJsonObject c{{QStringLiteral("termos"), s.seriesTerms}, {QStringLiteral("plano"), s.plane}};
            if (s.reconPlane >= 0)
                c[QStringLiteral("reconstrucao")] = QJsonObject{{QStringLiteral("plano"), s.reconPlane},
                                                                 {QStringLiteral("modo"), s.reconMode},
                                                                 {QStringLiteral("espessura"), s.reconThickness}};
            if (s.repeatOf >= 0)
                c[QStringLiteral("repete")] = s.repeatOf;
            if (s.hasWindow)
                c[QStringLiteral("janela")] = QJsonArray{s.windowCenter, s.windowWidth};
            cells.append(c);
        }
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
        for (const QJsonValue& v : o.value(QStringLiteral("quadros")).toArray()) {
            const QJsonObject c = v.toObject();
            ProtocolSlot s;
            s.seriesTerms = c.value(QStringLiteral("termos")).toString();
            s.plane = c.value(QStringLiteral("plano")).toString();
            const QJsonObject r = c.value(QStringLiteral("reconstrucao")).toObject();
            if (!r.isEmpty()) {
                const int plane = r.value(QStringLiteral("plano")).toInt(-1);
                s.reconPlane = plane >= 0 && plane <= 3 ? plane : -1;
                s.reconMode = std::clamp(r.value(QStringLiteral("modo")).toInt(), 0, 2);
                s.reconThickness = std::clamp(r.value(QStringLiteral("espessura")).toDouble(), 0.0, 100.0);
            }
            s.repeatOf = c.value(QStringLiteral("repete")).toInt(-1);
            const QJsonArray w = c.value(QStringLiteral("janela")).toArray();
            if (w.size() == 2 && w[1].toDouble() > 0) {
                s.hasWindow = true;
                s.windowCenter = w[0].toDouble();
                s.windowWidth = w[1].toDouble();
            }
            p.cells.push_back(s);
        }
        p.cells.resize(size_t(p.rows * p.cols));
        out.push_back(p);
    }
    return out;
}

} // namespace protocol
