#include "Calculators.h"
#include <limits>

#include <QLocale>
#include <cmath>

namespace calc {

namespace {

QString mm(double v, int decimals = 0)
{
    return QLocale(QLocale::Portuguese, QLocale::Brazil).toString(v, 'f', decimals);
}

// "TC em 3 meses" continua "TC"; "Sem necessidade" vira "sem necessidade"
QString lowerFirst(const QString& s)
{
    if (s.size() >= 2 && s.at(0).isUpper() && s.at(1).isUpper())
        return s;
    return s.left(1).toLower() + s.mid(1);
}

Result invalid(const QString& why)
{
    Result r;
    r.valid = false;
    r.category = why;
    return r;
}

} // namespace

// ============================== Fleischner 2017 ==============================
// MacMahon H et al. Guidelines for Management of Incidental Pulmonary Nodules Detected on CT Images: From the
// Fleischner Society 2017. Radiology 2017;284:228-243.
Result fleischner(const FleischnerInput& in)
{
    if (in.sizeMm <= 0)
        return invalid(QStringLiteral("Informe o tamanho do nódulo."));
    const int size = int(std::lround(in.sizeMm));   // média dos eixos, arredondada ao milímetro
    Result r;
    QString kind;
    if (in.type == NoduleType::Solid) {
        kind = in.multiple ? QStringLiteral("Nódulos sólidos") : QStringLiteral("Nódulo sólido");
        const QString band = size < 6 ? QStringLiteral("< 6 mm") : size <= 8 ? QStringLiteral("6 a 8 mm")
                                                                              : QStringLiteral("> 8 mm");
        r.category = QStringLiteral("Fleischner: %1 %2, %3").arg(kind.toLower(), band,
                                                                 in.highRisk ? QStringLiteral("alto risco")
                                                                             : QStringLiteral("baixo risco"));
        if (size < 6) {
            r.recommendation = in.highRisk ? QStringLiteral("TC opcional em 12 meses.")
                                           : QStringLiteral("Sem necessidade de seguimento de rotina.");
            r.risk = QStringLiteral("< 1%");
        } else if (size <= 8) {
            r.risk = QStringLiteral("1 a 2%");
            if (!in.multiple)
                r.recommendation = in.highRisk ? QStringLiteral("TC em 6 a 12 meses e, depois, TC em 18 a 24 meses.")
                                               : QStringLiteral("TC em 6 a 12 meses; depois, considerar TC em 18 a 24 meses.");
            else
                r.recommendation = in.highRisk ? QStringLiteral("TC em 3 a 6 meses e, depois, TC em 18 a 24 meses.")
                                               : QStringLiteral("TC em 3 a 6 meses; depois, considerar TC em 18 a 24 meses.");
        } else {
            r.risk = QStringLiteral("> 2% (até 3% ou mais conforme os fatores de risco)");
            r.recommendation = in.multiple ? QStringLiteral("TC em 3 a 6 meses; depois, considerar TC em 18 a 24 meses.")
                                           : QStringLiteral("Considerar TC em 3 meses, PET-TC ou amostragem de tecido.");
        }
    } else if (in.type == NoduleType::GroundGlass) {
        kind = in.multiple ? QStringLiteral("Nódulos em vidro fosco") : QStringLiteral("Nódulo em vidro fosco");
        r.category = QStringLiteral("Fleischner: %1 %2").arg(kind.toLower(), size < 6 ? QStringLiteral("< 6 mm")
                                                                                       : QStringLiteral("≥ 6 mm"));
        if (in.multiple)
            r.recommendation = size < 6 ? QStringLiteral("TC em 3 a 6 meses; se estáveis, considerar TC em 2 e 4 anos.")
                                        : QStringLiteral("TC em 3 a 6 meses; conduta seguinte conforme o nódulo mais "
                                                         "suspeito.");
        else
            r.recommendation = size < 6 ? QStringLiteral("Sem necessidade de seguimento de rotina.")
                                        : QStringLiteral("TC em 6 a 12 meses para confirmar persistência; depois, TC a "
                                                         "cada 2 anos até completar 5 anos.");
        r.risk = QStringLiteral("baixo; crescimento lento quando maligno");
    } else {
        kind = in.multiple ? QStringLiteral("Nódulos parcialmente sólidos") : QStringLiteral("Nódulo parcialmente sólido");
        r.category = QStringLiteral("Fleischner: %1 %2").arg(kind.toLower(), size < 6 ? QStringLiteral("< 6 mm")
                                                                                       : QStringLiteral("≥ 6 mm"));
        if (in.multiple)
            r.recommendation = size < 6 ? QStringLiteral("TC em 3 a 6 meses; se estáveis, considerar TC em 2 e 4 anos.")
                                        : QStringLiteral("TC em 3 a 6 meses; conduta seguinte conforme o nódulo mais "
                                                         "suspeito.");
        else if (size < 6)
            r.recommendation = QStringLiteral("Sem necessidade de seguimento de rotina.");
        else if (in.solidMm >= 6)
            r.recommendation = QStringLiteral("Componente sólido ≥ 6 mm: altamente suspeito se persistente (considerar "
                                              "PET-TC, biópsia ou ressecção). TC em 3 a 6 meses para confirmar "
                                              "persistência.");
        else
            r.recommendation = QStringLiteral("TC em 3 a 6 meses para confirmar persistência; se inalterado e componente "
                                              "sólido < 6 mm, TC anual por 5 anos.");
        r.risk = in.solidMm >= 6 ? QStringLiteral("alto se persistente") : QStringLiteral("intermediário");
    }
    QString desc = in.multiple ? QStringLiteral("%1, o maior medindo %2 mm (média dos eixos)").arg(kind, mm(in.sizeMm, 1))
                               : QStringLiteral("%1 medindo %2 mm (média dos eixos)").arg(kind, mm(in.sizeMm, 1));
    if (in.type == NoduleType::PartSolid && in.solidMm > 0)
        desc += QStringLiteral(", com componente sólido de %1 mm").arg(mm(in.solidMm, 1));
    r.reportText = QStringLiteral("%1. Segundo as recomendações da Sociedade Fleischner (2017)%2: %3")
                       .arg(desc, in.type == NoduleType::Solid
                                      ? (in.highRisk ? QStringLiteral(", paciente de alto risco")
                                                     : QStringLiteral(", paciente de baixo risco"))
                                      : QString(),
                            lowerFirst(r.recommendation));
    return r;
}

// ============================== Lung-RADS v2022 ==============================
// American College of Radiology. Lung-RADS v2022. Crescimento: aumento > 1,5 mm do diâmetro médio em 12 meses.
Result lungRads(const LungRadsInput& in)
{
    Result r;
    QString cat;
    QString why;
    if (in.incomplete) {
        cat = QStringLiteral("0");
        why = QStringLiteral("exame incompleto, exame anterior a comparar ou achado inflamatório/infeccioso");
    } else if (in.noNodules) {
        cat = QStringLiteral("1");
        why = QStringLiteral("sem nódulos pulmonares");
    } else if (in.benignFeatures) {
        cat = QStringLiteral("1");
        why = QStringLiteral("nódulo com características benignas (calcificação benigna ou gordura)");
    } else {
        if (in.sizeMm <= 0)
            return invalid(QStringLiteral("Informe o diâmetro médio do nódulo."));
        const double s = in.sizeMm, solid = in.solidMm;
        if (in.type == NoduleType::Solid) {
            auto baselineCat = [&]() {
                return s < 6 ? QStringLiteral("2") : s < 8 ? QStringLiteral("3") : s < 15 ? QStringLiteral("4A")
                                                                                        : QStringLiteral("4B");
            };
            if (in.juxtapleural && s < 10 && (in.status == ScreenStatus::Baseline || in.status == ScreenStatus::New)) {
                cat = QStringLiteral("2");
                why = QStringLiteral("nódulo justapleural/perifissural sólido < 10 mm com morfologia benigna");
            } else if (in.status == ScreenStatus::Baseline) {
                cat = baselineCat();
                why = QStringLiteral("nódulo sólido de %1 mm no exame inicial").arg(mm(s, 1));
            } else if (in.status == ScreenStatus::New) {
                cat = s < 4 ? QStringLiteral("2") : s < 6 ? QStringLiteral("3") : s < 8 ? QStringLiteral("4A")
                                                                                     : QStringLiteral("4B");
                why = QStringLiteral("nódulo sólido novo de %1 mm").arg(mm(s, 1));
            } else if (in.status == ScreenStatus::Growing) {
                cat = s < 8 ? QStringLiteral("4A") : QStringLiteral("4B");
                why = QStringLiteral("nódulo sólido em crescimento, com %1 mm").arg(mm(s, 1));
            } else {
                const QString b = baselineCat();
                cat = b == QStringLiteral("4A") ? QStringLiteral("3") : b == QStringLiteral("4B") ? b : QStringLiteral("2");
                why = QStringLiteral("nódulo sólido estável de %1 mm (categoria 3 estável em 6 meses passa a 2; "
                                     "4A estável em 3 meses passa a 3)").arg(mm(s, 1));
            }
        } else if (in.type == NoduleType::PartSolid) {
            if (in.status == ScreenStatus::Baseline) {
                cat = s < 6 ? QStringLiteral("2") : solid < 6 ? QStringLiteral("3") : solid < 8 ? QStringLiteral("4A")
                                                                                             : QStringLiteral("4B");
            } else if (in.status == ScreenStatus::New || in.status == ScreenStatus::Growing) {
                if (in.status == ScreenStatus::New && s < 6)
                    cat = QStringLiteral("3");
                else
                    cat = solid < 4 ? QStringLiteral("4A") : QStringLiteral("4B");
            } else {
                cat = s < 6 ? QStringLiteral("2") : solid < 6 ? QStringLiteral("2") : solid < 8 ? QStringLiteral("3")
                                                                                             : QStringLiteral("4B");
            }
            why = QStringLiteral("nódulo parcialmente sólido de %1 mm com componente sólido de %2 mm")
                      .arg(mm(s, 1), mm(solid, 1));
        } else {   // vidro fosco
            if (s < 30 || in.status == ScreenStatus::Stable || in.status == ScreenStatus::Growing)
                cat = QStringLiteral("2");
            else
                cat = QStringLiteral("3");
            why = QStringLiteral("nódulo em vidro fosco de %1 mm").arg(mm(s, 1));
        }
        if (in.endobronchialProximal && (cat == QStringLiteral("2") || cat == QStringLiteral("3"))) {
            cat = QStringLiteral("4A");
            why = QStringLiteral("nódulo endobrônquico segmentar ou mais proximal");
        }
        if (in.suspiciousFeatures && (cat == QStringLiteral("3") || cat.startsWith(QLatin1Char('4'))))
            cat = QStringLiteral("4X");
    }
    r.category = QStringLiteral("Lung-RADS %1%2").arg(cat, in.significantOther ? QStringLiteral("S") : QString());
    if (cat == QStringLiteral("0")) {
        r.risk = QStringLiteral("incompleto");
        r.recommendation = QStringLiteral("Comparar com exame anterior ou TC de baixa dose em 1 a 3 meses.");
    } else if (cat == QStringLiteral("1") || cat == QStringLiteral("2")) {
        r.risk = QStringLiteral("< 1%");
        r.recommendation = QStringLiteral("Continuar o rastreamento anual: TC de baixa dose em 12 meses.");
    } else if (cat == QStringLiteral("3")) {
        r.risk = QStringLiteral("1 a 2%");
        r.recommendation = QStringLiteral("TC de baixa dose em 6 meses.");
    } else if (cat == QStringLiteral("4A")) {
        r.risk = QStringLiteral("5 a 15%");
        r.recommendation = QStringLiteral("TC de baixa dose em 3 meses; PET-TC pode ser considerado se houver "
                                          "componente sólido ≥ 8 mm.");
    } else {
        r.risk = QStringLiteral("> 15%");
        r.recommendation = QStringLiteral("TC de tórax com ou sem contraste, PET-TC e/ou amostragem de tecido, "
                                          "conforme a probabilidade de malignidade e as comorbidades.");
    }
    r.reportText = QStringLiteral("%1 (%2). Conduta sugerida: %3%4")
                       .arg(r.category, why, lowerFirst(r.recommendation),
                            in.significantOther ? QStringLiteral(" Há achado significativo não relacionado a câncer "
                                                                 "de pulmão (modificador S).")
                                                : QString());
    return r;
}

// ============================== ACR TI-RADS 2017 ==============================
// Tessler FN et al. ACR Thyroid Imaging, Reporting and Data System (TI-RADS): White Paper of the ACR TI-RADS
// Committee. J Am Coll Radiol 2017;14:587-595.
int tiradsPoints(const TiradsInput& in)
{
    if (in.composition == TrComposition::Spongiform)
        return 0;   // espongiforme: não somar pontos das outras categorias
    int p = 0;
    p += in.composition == TrComposition::Mixed ? 1 : in.composition == TrComposition::Solid ? 2 : 0;
    if (in.composition != TrComposition::Cystic)
        p += in.echo == TrEcho::HyperIso ? 1 : in.echo == TrEcho::Hypo ? 2 : in.echo == TrEcho::VeryHypo ? 3 : 0;
    p += in.tallerThanWide ? 3 : 0;
    p += in.margin == TrMargin::Lobulated ? 2 : in.margin == TrMargin::Extrathyroidal ? 3 : 0;
    p += (in.macrocalc ? 1 : 0) + (in.rimCalc ? 2 : 0) + (in.punctate ? 3 : 0);
    return p;
}

Result tirads(const TiradsInput& in)
{
    const int p = tiradsPoints(in);
    Result r;
    int level;
    if (p <= 1)
        level = 1;
    else if (p == 2)
        level = 2;
    else if (p == 3)
        level = 3;
    else if (p <= 6)
        level = 4;
    else
        level = 5;
    static const char* names[] = {"", "benigno", "não suspeito", "levemente suspeito", "moderadamente suspeito",
                                  "altamente suspeito"};
    static const char* risks[] = {"", "0,3%", "1,5%", "4,8%", "9,1%", "35%"};
    r.category = QStringLiteral("ACR TI-RADS TR%1 (%2 ponto%3): %4")
                     .arg(level).arg(p).arg(p == 1 ? QString() : QStringLiteral("s")).arg(QString::fromUtf8(names[level]));
    r.risk = QString::fromUtf8(risks[level]);
    const double cm = in.sizeMm / 10.0;
    double fna = 0, follow = 0;
    QString schedule;
    if (level == 3) {
        fna = 2.5; follow = 1.5; schedule = QStringLiteral("1, 3 e 5 anos");
    } else if (level == 4) {
        fna = 1.5; follow = 1.0; schedule = QStringLiteral("1, 2, 3 e 5 anos");
    } else if (level == 5) {
        fna = 1.0; follow = 0.5; schedule = QStringLiteral("anualmente por até 5 anos");
    }
    if (level <= 2) {
        r.recommendation = QStringLiteral("Sem indicação de PAAF.");
    } else if (in.sizeMm <= 0) {
        r.recommendation = QStringLiteral("PAAF se ≥ %1 cm; seguimento se ≥ %2 cm (%3).")
                               .arg(mm(fna, 1), mm(follow, 1), schedule);
    } else if (cm >= fna) {
        r.recommendation = QStringLiteral("PAAF (nódulo de %1 cm; limiar %2 cm).").arg(mm(cm, 1), mm(fna, 1));
    } else if (cm >= follow) {
        r.recommendation = QStringLiteral("Seguimento ultrassonográfico em %1 (nódulo de %2 cm; PAAF a partir de %3 cm).")
                               .arg(schedule, mm(cm, 1), mm(fna, 1));
    } else {
        r.recommendation = QStringLiteral("Sem indicação de PAAF ou seguimento pelo tamanho (%1 cm; seguimento a partir "
                                          "de %2 cm).").arg(mm(cm, 1), mm(follow, 1));
    }
    r.reportText = QStringLiteral("Nódulo tireoidiano%1 classificado como ACR TI-RADS TR%2 (%3 ponto%4, %5). %6")
                       .arg(in.sizeMm > 0 ? QStringLiteral(" de %1 cm").arg(mm(cm, 1)) : QString())
                       .arg(level).arg(p).arg(p == 1 ? QString() : QStringLiteral("s"))
                       .arg(QString::fromUtf8(names[level]), r.recommendation);
    return r;
}

// ============================== Bosniak 2019 ==============================
// Silverman SG et al. Bosniak Classification of Cystic Renal Masses, Version 2019. Radiology 2019;292:475-488.
Result bosniak(const BosniakInput& in)
{
    QString cls, why;
    switch (in.kind) {
    case BosniakKind::HomogeneousSimple:
        cls = QStringLiteral("I"); why = QStringLiteral("conteúdo líquido simples homogêneo, parede fina e lisa");
        break;
    case BosniakKind::Hyperattenuating:
        cls = QStringLiteral("II"); why = QStringLiteral("massa homogênea hiperatenuante (≥ 70 UH) sem contraste");
        break;
    case BosniakKind::NonEnhancingHigh:
        cls = QStringLiteral("II"); why = QStringLiteral("massa homogênea > 20 UH sem realce em protocolo renal");
        break;
    case BosniakKind::PortalLow:
        cls = QStringLiteral("II"); why = QStringLiteral("massa homogênea de 21 a 30 UH na fase portal");
        break;
    case BosniakKind::TooSmall:
        cls = QStringLiteral("II"); why = QStringLiteral("massa homogênea hipoatenuante pequena demais para caracterizar");
        break;
    case BosniakKind::MrT1Bright:
        cls = QStringLiteral("II"); why = QStringLiteral("massa homogênea acentuadamente hiperintensa em T1 sem contraste");
        break;
    case BosniakKind::MrT1Heterogeneous:
        cls = QStringLiteral("IIF");
        why = QStringLiteral("massa heterogeneamente hiperintensa em T1 com saturação de gordura");
        break;
    case BosniakKind::Cystic:
        if (in.nodule) {
            cls = QStringLiteral("IV"); why = QStringLiteral("nódulo com realce");
        } else if (in.wallMm >= 4 || (in.septa > 0 && in.septaMm >= 4) || in.irregular) {
            cls = QStringLiteral("III");
            why = in.irregular ? QStringLiteral("parede ou septo com realce irregular")
                               : QStringLiteral("parede ou septo espesso (≥ 4 mm) com realce");
        } else if (in.wallMm == 3 || (in.septa > 0 && in.septaMm == 3) || in.septa >= 4) {
            cls = QStringLiteral("IIF");
            why = in.septa >= 4 && in.wallMm <= 2 && in.septaMm <= 2
                      ? QStringLiteral("múltiplos (≥ 4) septos finos e lisos com realce")
                      : QStringLiteral("parede ou septo liso minimamente espessado (3 mm) com realce");
        } else if (in.septa >= 1) {
            cls = QStringLiteral("II"); why = QStringLiteral("poucos (1 a 3) septos finos e lisos");
        } else {
            cls = QStringLiteral("I"); why = QStringLiteral("parede fina (≤ 2 mm) e lisa, sem septos");
        }
        break;
    }
    Result r;
    r.category = QStringLiteral("Bosniak %1").arg(cls);
    if (cls == QStringLiteral("I") || cls == QStringLiteral("II")) {
        r.risk = QStringLiteral("benigna (≈ 0%)");
        r.recommendation = QStringLiteral("Sem necessidade de seguimento.");
    } else if (cls == QStringLiteral("IIF")) {
        r.risk = QStringLiteral("≈ 10%");
        r.recommendation = QStringLiteral("Seguimento por imagem em 6 e 12 meses e, depois, anual por 5 anos.");
    } else if (cls == QStringLiteral("III")) {
        r.risk = QStringLiteral("≈ 50%");
        r.recommendation = QStringLiteral("Cirurgia (nefrectomia parcial) ou vigilância ativa, conforme o caso.");
    } else {
        r.risk = QStringLiteral("≈ 90%");
        r.recommendation = QStringLiteral("Cirurgia (nefrectomia parcial ou radical) ou ablação, conforme o caso.");
    }
    r.reportText = QStringLiteral("Massa renal cística classificada como Bosniak %1 (versão 2019): %2. %3")
                       .arg(cls, why, r.recommendation);
    return r;
}

// ============================== BI-RADS 5ª edição ==============================
Result birads(const BiradsInput& in)
{
    const QString c = in.category.toUpper();
    Result r;
    r.category = QStringLiteral("BI-RADS %1").arg(c);
    QString meaning;
    if (c == QStringLiteral("0")) {
        meaning = QStringLiteral("incompleto");
        r.risk = QStringLiteral("—");
        r.recommendation = QStringLiteral("Avaliação adicional por imagem e/ou comparação com exames anteriores.");
    } else if (c == QStringLiteral("1")) {
        meaning = QStringLiteral("negativo");
        r.risk = QStringLiteral("≈ 0%");
        r.recommendation = QStringLiteral("Rastreamento de rotina.");
    } else if (c == QStringLiteral("2")) {
        meaning = QStringLiteral("achado benigno");
        r.risk = QStringLiteral("≈ 0%");
        r.recommendation = QStringLiteral("Rastreamento de rotina.");
    } else if (c == QStringLiteral("3")) {
        meaning = QStringLiteral("achado provavelmente benigno");
        r.risk = QStringLiteral("> 0% e ≤ 2%");
        r.recommendation = QStringLiteral("Controle em curto intervalo (6 meses) ou vigilância contínua.");
    } else if (c == QStringLiteral("4A")) {
        meaning = QStringLiteral("baixa suspeita de malignidade");
        r.risk = QStringLiteral("> 2% e ≤ 10%");
        r.recommendation = QStringLiteral("Diagnóstico tecidual.");
    } else if (c == QStringLiteral("4B")) {
        meaning = QStringLiteral("moderada suspeita de malignidade");
        r.risk = QStringLiteral("> 10% e ≤ 50%");
        r.recommendation = QStringLiteral("Diagnóstico tecidual.");
    } else if (c == QStringLiteral("4C")) {
        meaning = QStringLiteral("alta suspeita de malignidade");
        r.risk = QStringLiteral("> 50% e < 95%");
        r.recommendation = QStringLiteral("Diagnóstico tecidual.");
    } else if (c == QStringLiteral("5")) {
        meaning = QStringLiteral("altamente sugestivo de malignidade");
        r.risk = QStringLiteral("≥ 95%");
        r.recommendation = QStringLiteral("Diagnóstico tecidual.");
    } else if (c == QStringLiteral("6")) {
        meaning = QStringLiteral("malignidade comprovada por biópsia");
        r.risk = QStringLiteral("comprovada");
        r.recommendation = QStringLiteral("Excisão cirúrgica quando clinicamente apropriado.");
    } else {
        return invalid(QStringLiteral("Categoria desconhecida."));
    }
    QString density;
    switch (in.density.toLower().toLatin1()) {
    case 'a': density = QStringLiteral("Mamas predominantemente adiposas (padrão A)."); break;
    case 'b': density = QStringLiteral("Áreas esparsas de tecido fibroglandular (padrão B)."); break;
    case 'c': density = QStringLiteral("Mamas heterogeneamente densas, o que pode ocultar pequenos nódulos (padrão C).");
        break;
    case 'd': density = QStringLiteral("Mamas extremamente densas, o que reduz a sensibilidade da mamografia "
                                       "(padrão D).");
        break;
    default: break;
    }
    const QString modality = in.modality == QStringLiteral("US") ? QStringLiteral("ultrassonografia")
                             : in.modality == QStringLiteral("RM") ? QStringLiteral("ressonância magnética")
                                                                   : QStringLiteral("mamografia");
    r.reportText = (in.modality == QStringLiteral("MG") && !density.isEmpty() ? density + QLatin1Char(' ') : QString()) +
                   QStringLiteral("Categoria BI-RADS %1 (%2): %3. Recomendação: %4")
                       .arg(c, modality, meaning, lowerFirst(r.recommendation));
    return r;
}

// ============================== LI-RADS TC/RM v2018 ==============================
// American College of Radiology. CT/MRI LI-RADS v2018 Core. Aplica-se a pacientes de alto risco para CHC.
Result lirads(const LiradsInput& in)
{
    Result r;
    QString cat;
    if (in.tumorInVein) {
        cat = QStringLiteral("LR-TIV");
    } else if (in.lrM) {
        cat = QStringLiteral("LR-M");
    } else {
        if (in.sizeMm <= 0)
            return invalid(QStringLiteral("Informe o tamanho da observação."));
        const int n = int(in.washout) + int(in.capsule) + int(in.growth);
        int c;
        if (!in.aphe) {
            c = n == 0 ? 3 : 4;
        } else if (in.sizeMm < 10) {
            c = n == 0 ? 3 : 4;
        } else if (in.sizeMm < 20) {
            if (n == 0)
                c = 3;
            else if (n == 1)
                c = in.capsule ? 4 : 5;   // só cápsula: LR-4; "washout" ou crescimento: LR-5
            else
                c = 5;
        } else {
            c = n == 0 ? 4 : 5;
        }
        // achados auxiliares: sobem até LR-4 (nunca para LR-5) ou descem uma categoria; se houver dos dois, não mudam
        if (in.ancillaryMalignancy && !in.ancillaryBenign && c < 4)
            c += 1;
        else if (in.ancillaryBenign && !in.ancillaryMalignancy && c > 1)
            c -= 1;
        cat = QStringLiteral("LR-%1").arg(c);
    }
    r.category = cat;
    if (cat == QStringLiteral("LR-1")) {
        r.risk = QStringLiteral("definitivamente benigno");
        r.recommendation = QStringLiteral("Retornar à vigilância.");
    } else if (cat == QStringLiteral("LR-2")) {
        r.risk = QStringLiteral("provavelmente benigno");
        r.recommendation = QStringLiteral("Retornar à vigilância em 6 meses; considerar repetir o exame diagnóstico em "
                                          "até 6 meses.");
    } else if (cat == QStringLiteral("LR-3")) {
        r.risk = QStringLiteral("probabilidade intermediária de CHC");
        r.recommendation = QStringLiteral("Repetir ou realizar outro exame diagnóstico em 3 a 6 meses.");
    } else if (cat == QStringLiteral("LR-4")) {
        r.risk = QStringLiteral("provavelmente CHC");
        r.recommendation = QStringLiteral("Discussão multidisciplinar; pode incluir biópsia, ou repetir/outro exame "
                                          "diagnóstico em até 3 meses.");
    } else if (cat == QStringLiteral("LR-5")) {
        r.risk = QStringLiteral("definitivamente CHC");
        r.recommendation = QStringLiteral("Discussão multidisciplinar para definir a conduta; biópsia não é necessária "
                                          "para o diagnóstico.");
    } else if (cat == QStringLiteral("LR-M")) {
        r.risk = QStringLiteral("provável ou definitivamente maligno, não específico de CHC");
        r.recommendation = QStringLiteral("Discussão multidisciplinar; frequentemente é necessária biópsia.");
    } else {
        r.risk = QStringLiteral("tumor em veia");
        r.recommendation = QStringLiteral("Discussão multidisciplinar; pode incluir biópsia.");
    }
    QStringList feats;
    if (!in.tumorInVein && !in.lrM) {
        if (in.aphe)
            feats << QStringLiteral("hiper-realce arterial não periférico");
        if (in.washout)
            feats << QStringLiteral("\"washout\" não periférico");
        if (in.capsule)
            feats << QStringLiteral("cápsula com realce");
        if (in.growth)
            feats << QStringLiteral("crescimento limiar");
    }
    r.reportText = QStringLiteral("Observação hepática%1%2, classificada como %3 (LI-RADS TC/RM v2018: %4). %5")
                       .arg(in.sizeMm > 0 ? QStringLiteral(" de %1 mm").arg(mm(in.sizeMm, 0)) : QString(),
                            feats.isEmpty() ? QString() : QStringLiteral(" com ") + feats.join(QStringLiteral(", ")),
                            cat, r.risk, r.recommendation);
    return r;
}

// ============================== PI-RADS v2.1 ==============================
// Turkbey B et al. Prostate Imaging Reporting and Data System Version 2.1. Eur Urol 2019;76:340-351.
Result pirads(const PiradsInput& in)
{
    if (in.t2 < 1 || in.t2 > 5 || in.dwi < 1 || in.dwi > 5)
        return invalid(QStringLiteral("Escores de T2 e difusão devem ser de 1 a 5."));
    int c;
    QString rule;
    if (in.zone == ProstateZone::Peripheral) {
        c = in.dwi;   // zona periférica: difusão é a sequência dominante
        rule = QStringLiteral("difusão %1").arg(in.dwi);
        if (in.dwi == 3 && in.dcePositive) {
            c = 4;
            rule += QStringLiteral(", contraste dinâmico positivo eleva para 4");
        }
    } else {
        c = in.t2;   // zona de transição: T2 é a sequência dominante
        rule = QStringLiteral("T2 %1").arg(in.t2);
        if (in.t2 == 2 && in.dwi >= 4) {
            c = 3;
            rule += QStringLiteral(", difusão %1 eleva para 3").arg(in.dwi);
        } else if (in.t2 == 3 && in.dwi == 5) {
            c = 4;
            rule += QStringLiteral(", difusão 5 eleva para 4");
        }
    }
    static const char* risk[] = {"", "muito baixa (câncer clinicamente significativo muito improvável)",
                                 "baixa (câncer clinicamente significativo improvável)",
                                 "intermediária (presença de câncer clinicamente significativo é incerta)",
                                 "alta (câncer clinicamente significativo provável)",
                                 "muito alta (câncer clinicamente significativo muito provável)"};
    Result r;
    r.category = QStringLiteral("PI-RADS %1").arg(c);
    r.risk = QString::fromUtf8(risk[c]);
    r.recommendation = c >= 4 ? QStringLiteral("Considerar biópsia dirigida.")
                       : c == 3 ? QStringLiteral("Biópsia conforme o contexto clínico (PSA, densidade do PSA, história).")
                                : QStringLiteral("Biópsia geralmente não indicada pela RM; seguir o contexto clínico.");
    r.reportText = QStringLiteral("Lesão na zona %1 classificada como PI-RADS %2 (v2.1; %3): probabilidade %4.")
                       .arg(in.zone == ProstateZone::Peripheral ? QStringLiteral("periférica")
                                                                : QStringLiteral("de transição"))
                       .arg(c)
                       .arg(rule, r.risk);
    return r;
}

// ============================== O-RADS US v2022 ==============================
// American College of Radiology. O-RADS US v2022 Assessment Categories.
Result orads(const OradsInput& in)
{
    int c = 0;
    QString desc;
    const double s = in.sizeCm;
    const bool big = s >= 10;
    const QString cs = QStringLiteral("escore de cor %1").arg(in.colorScore);
    if (in.ascitesOrNodules) {
        c = 5;
        desc = QStringLiteral("ascite e/ou nódulos peritoneais");
    } else {
        switch (in.lesion) {
        case OradsLesion::NormalFollicle:
            if (in.postmenopausal)
                return invalid(QStringLiteral("Folículo/corpo lúteo: só na pré-menopausa."));
            c = 1;
            desc = QStringLiteral("folículo ou corpo lúteo (≤ 3 cm)");
            break;
        case OradsLesion::SimpleCyst:
            if (s <= 0)
                return invalid(QStringLiteral("Informe o tamanho."));
            if (!in.postmenopausal && s <= 3) {
                c = 1;
                desc = QStringLiteral("cisto simples ≤ 3 cm (folículo)");
            } else {
                c = big ? 3 : 2;
                desc = QStringLiteral("cisto simples de %1 cm").arg(mm(s, 1));
            }
            break;
        case OradsLesion::ClassicBenign:
            c = big ? 3 : 2;
            desc = QStringLiteral("lesão benigna clássica de %1 cm").arg(mm(s, 1));
            break;
        case OradsLesion::UniBiSmooth:
            c = big ? 3 : 2;
            desc = QStringLiteral("cisto uni ou bilocular de parede lisa, sem componente sólido, de %1 cm").arg(mm(s, 1));
            break;
        case OradsLesion::UniIrregular:
            c = 3;
            desc = QStringLiteral("cisto unilocular com parede interna irregular (< 3 mm)");
            break;
        case OradsLesion::MultiSmooth:
            c = in.colorScore >= 4 ? 4 : big ? 4 : 3;
            desc = QStringLiteral("cisto multilocular de parede lisa, sem componente sólido, de %1 cm, %2")
                       .arg(mm(s, 1), cs);
            break;
        case OradsLesion::MultiIrregular:
            c = 4;
            desc = QStringLiteral("cisto multilocular com parede interna e/ou septo irregular, %1").arg(cs);
            break;
        case OradsLesion::UniSolid:
            c = in.papillary >= 4 ? 5 : 4;
            desc = QStringLiteral("cisto unilocular com componente sólido (%1 projeç%2 papilar%3), %4")
                       .arg(in.papillary)
                       .arg(in.papillary == 1 ? QStringLiteral("ão") : QStringLiteral("ões"))
                       .arg(in.papillary == 1 ? QString() : QStringLiteral("es"))
                       .arg(cs);
            break;
        case OradsLesion::BiMultiSolid:
            c = in.colorScore >= 3 ? 5 : 4;
            desc = QStringLiteral("cisto bi ou multilocular com componente sólido, %1").arg(cs);
            break;
        case OradsLesion::SolidSmooth:
            c = in.colorScore <= 1 ? 3 : in.colorScore <= 3 ? 4 : 5;
            desc = QStringLiteral("lesão sólida de contorno liso, %1").arg(cs);
            break;
        case OradsLesion::SolidIrregular:
            c = 5;
            desc = QStringLiteral("lesão sólida de contorno irregular");
            break;
        }
    }
    Result r;
    r.category = QStringLiteral("O-RADS US %1").arg(c);
    switch (c) {
    case 1:
        r.risk = QStringLiteral("normal (pré-menopausa)");
        r.recommendation = QStringLiteral("Sem necessidade de seguimento.");
        break;
    case 2:
        r.risk = QStringLiteral("quase certamente benigno (< 1%)");
        if (in.lesion == OradsLesion::SimpleCyst)
            r.recommendation = s <= 5 ? QStringLiteral("Sem necessidade de seguimento.")
                                      : QStringLiteral("Ultrassonografia de controle em 12 meses.");
        else
            r.recommendation = QStringLiteral("Seguimento conforme o tipo de lesão, o tamanho e o status menopausal "
                                              "(O-RADS US v2022).");
        break;
    case 3:
        r.risk = QStringLiteral("baixo risco (1% a < 10%)");
        r.recommendation = QStringLiteral("Se não houver indicação cirúrgica, avaliação por ultrassonografista "
                                          "especializado ou RM; conduta pelo ginecologista.");
        break;
    case 4:
        r.risk = QStringLiteral("risco intermediário (10% a < 50%)");
        r.recommendation = QStringLiteral("Ultrassonografista especializado ou RM (O-RADS RM); conduta pelo ginecologista "
                                          "com apoio do oncologista ginecológico, ou pelo oncologista ginecológico.");
        break;
    default:
        r.risk = QStringLiteral("alto risco (≥ 50%)");
        r.recommendation = QStringLiteral("Encaminhar ao oncologista ginecológico.");
        break;
    }
    r.reportText = QStringLiteral("Lesão anexial: %1, classificada como O-RADS US %2 (v2022; %3). %4")
                       .arg(desc).arg(c).arg(r.risk, r.recommendation);
    return r;
}

// ============================== Washout adrenal ==============================
// ACR Incidental Findings Committee (Mayo-Smith WW et al., J Am Coll Radiol 2017;14:1038-1044); Caoili EM et al.,
// Radiology 2002;222:629-633. Absoluto ≥ 60% ou relativo ≥ 40% na fase de 15 min: compatível com adenoma.
double absoluteWashout(double unenhanced, double portal, double delayed)
{
    const double d = portal - unenhanced;
    return d > 0 ? 100.0 * (portal - delayed) / d : std::numeric_limits<double>::quiet_NaN();
}

double relativeWashout(double portal, double delayed)
{
    return portal > 0 ? 100.0 * (portal - delayed) / portal : std::numeric_limits<double>::quiet_NaN();
}

Result adrenalWashout(const WashoutInput& in)
{
    Result r;
    const QLocale br(QLocale::Portuguese, QLocale::Brazil);
    auto pct = [&](double v) { return br.toString(v, 'f', 0) + QStringLiteral("%"); };
    if (in.hasUnenhanced && in.unenhancedHu <= 10) {
        r.category = QStringLiteral("Adenoma rico em lipídio");
        r.risk = QStringLiteral("Densidade sem contraste ≤ 10 UH: característica de adenoma.");
        r.recommendation = QStringLiteral("Sem necessidade de seguimento por imagem se < 4 cm e sem história de neoplasia "
                                          "(avaliar hiperfunção se clinicamente indicado).");
        r.reportText = QStringLiteral("Nódulo adrenal com densidade de %1 UH na fase sem contraste, compatível com adenoma "
                                      "rico em lipídio.").arg(br.toString(in.unenhancedHu, 'f', 0));
        return r;
    }
    if (in.portalHu <= in.delayedHu || in.portalHu <= 0 || (in.hasUnenhanced && in.portalHu <= in.unenhancedHu)) {
        r.valid = false;
        r.category = QStringLiteral("Dados insuficientes: a fase portal deve ter realce maior que a tardia e a sem contraste");
        return r;
    }
    const double rel = relativeWashout(in.portalHu, in.delayedHu);
    const double abs = in.hasUnenhanced ? absoluteWashout(in.unenhancedHu, in.portalHu, in.delayedHu)
                                        : std::numeric_limits<double>::quiet_NaN();
    const bool adenoma = (!std::isnan(abs) && abs >= 60) || rel >= 40;
    QString values = std::isnan(abs) ? QStringLiteral("washout relativo de %1").arg(pct(rel))
                                     : QStringLiteral("washout absoluto de %1 e relativo de %2").arg(pct(abs), pct(rel));
    r.category = adenoma ? QStringLiteral("Compatível com adenoma") : QStringLiteral("Indeterminado");
    r.risk = QStringLiteral("Washout %1%2.")
                 .arg(std::isnan(abs) ? QString() : QStringLiteral("absoluto %1, ").arg(pct(abs)))
                 .arg(QStringLiteral("relativo %1").arg(pct(rel)));
    r.recommendation = adenoma ? QStringLiteral("Washout acima dos limiares (absoluto ≥ 60% ou relativo ≥ 40%).")
                               : QStringLiteral("Washout abaixo dos limiares: considerar RM com chemical shift, comparação "
                                                "com exames anteriores ou seguimento, conforme o tamanho e o contexto.");
    r.reportText = adenoma ? QStringLiteral("Nódulo adrenal com %1 na fase tardia, compatível com adenoma.").arg(values)
                           : QStringLiteral("Nódulo adrenal com %1 na fase tardia, abaixo dos limiares de adenoma "
                                            "(indeterminado).").arg(values);
    return r;
}

} // namespace calc
