#include "GuidedMeasure.h"
#include <QLocale>
#include <algorithm>
#include <cmath>
#include <map>

namespace guided {

namespace {

QString num(double v, int decimals = 1)
{
    QLocale br(QLocale::Portuguese, QLocale::Brazil);
    return br.toString(v, 'f', decimals);
}

QString sideWord(const Options& o, bool feminine = false)
{
    bool right;
    if (o.side == Side::Right)
        right = true;
    else if (o.side == Side::Left)
        right = false;
    else if (o.hasSideGuess)
        right = o.sideGuessRight;
    else
        return QString();
    if (feminine)
        return right ? QStringLiteral("direita") : QStringLiteral("esquerda");
    return right ? QStringLiteral("direito") : QStringLiteral("esquerdo");
}

const Mark* done(const QVector<Mark>& m, int i)
{
    return i < m.size() && m[i].done ? &m[i] : nullptr;
}

} // namespace

QString title(Kind k)
{
    switch (k) {
    case Kind::TaGt: return QStringLiteral("Distância TA-GT (joelho)");
    case Kind::Carotid: return QStringLiteral("Estenose carotídea (NASCET / ECST)");
    case Kind::RenalStone: return QStringLiteral("Cálculo renal");
    case Kind::PleuralEffusion: return QStringLiteral("Derrame pleural (Hazlinger)");
    case Kind::Ribs: return QStringLiteral("Contador de arcos costais");
    }
    return {};
}

QString shortName(Kind k)
{
    switch (k) {
    case Kind::TaGt: return QStringLiteral("tagt");
    case Kind::Carotid: return QStringLiteral("nascet");
    case Kind::RenalStone: return QStringLiteral("calculo_renal");
    case Kind::PleuralEffusion: return QStringLiteral("derrame_pleural");
    case Kind::Ribs: return QStringLiteral("costelas");
    }
    return {};
}

bool usesSide(Kind k)
{
    return k != Kind::TaGt || true;   // todos aceitam o lado (joelho, carótida, rim, hemitórax, costelas)
}

bool isCounter(Kind k)
{
    return k == Kind::Ribs;
}

QVector<Step> steps(Kind k)
{
    switch (k) {
    case Kind::TaGt:
        return {{StepType::Line, QStringLiteral("Côndilos"),
                 QStringLiteral("Corte axial dos côndilos femorais: arraste uma linha tangente às bordas posteriores dos côndilos.")},
                {StepType::Point, QStringLiteral("GT"),
                 QStringLiteral("Corte axial da tróclea: clique no ponto mais profundo da garganta troclear.")},
                {StepType::Point, QStringLiteral("TA"),
                 QStringLiteral("Corte axial da tuberosidade anterior da tíbia: clique no ponto mais anterior da tuberosidade "
                                "(na inserção do tendão patelar).")}};
    case Kind::Carotid:
        return {{StepType::Line, QStringLiteral("Luz"),
                 QStringLiteral("No ponto de maior estenose: arraste uma linha pelo menor diâmetro da luz residual.")},
                {StepType::Line, QStringLiteral("ACI"),
                 QStringLiteral("Carótida interna distal, normal e de paredes paralelas, além do bulbo: arraste o diâmetro da luz (NASCET).")},
                {StepType::Line, QStringLiteral("Bulbo"),
                 QStringLiteral("No mesmo ponto da estenose: arraste o diâmetro estimado do bulbo, de parede externa a parede "
                                "externa (ECST). Pode pular."),
                 true}};
    case Kind::RenalStone:
        return {{StepType::Line, QStringLiteral("Cálculo"),
                 QStringLiteral("Arraste o maior diâmetro do cálculo (a densidade é medida no círculo desse diâmetro).")},
                {StepType::Point, QStringLiteral("Polo sup."),
                 QStringLiteral("Clique no polo superior do mesmo rim (último corte com rim). Pode pular."), true},
                {StepType::Point, QStringLiteral("Polo inf."),
                 QStringLiteral("Clique no polo inferior do mesmo rim (último corte com rim). Pode pular."), true}};
    case Kind::PleuralEffusion:
        return {{StepType::Line, QStringLiteral("b"),
                 QStringLiteral("No plano axial, no corte de maior derrame: arraste a espessura máxima da lâmina líquida, "
                                "perpendicular à parede torácica.")}};
    case Kind::Ribs:
        return {{StepType::Point, QStringLiteral("Arco"),
                 QStringLiteral("Clique em cada arco costal, em ordem; cada clique recebe o número seguinte. "
                                "Escolha o lado e o primeiro número acima.")}};
    }
    return {};
}

int currentStep(Kind k, const QVector<Mark>& marks)
{
    if (isCounter(k))
        return 0;
    const int n = int(steps(k).size());
    for (int i = 0; i < n; ++i)
        if (i >= marks.size() || (!marks[i].done && !marks[i].skipped))
            return i;
    return n;
}

bool complete(Kind k, const QVector<Mark>& marks)
{
    return !isCounter(k) && currentStep(k, marks) >= int(steps(k).size());
}

bool circleDensity(const LoadedImage& img, const QPointF& a, const QPointF& b, double* mean, double* max)
{
    const QPointF c = (a + b) / 2;
    const double sx = img.hasSpacing ? img.spacingX : 1, sy = img.hasSpacing ? img.spacingY : 1;
    const double rMm = std::hypot((b.x() - a.x()) * sx, (b.y() - a.y()) * sy) / 2;
    if (img.isColor || rMm <= 0)
        return false;
    const int x0 = std::max(0, int(std::floor(c.x() - rMm / sx - 1))), x1 = std::min(img.width - 1, int(std::ceil(c.x() + rMm / sx + 1)));
    const int y0 = std::max(0, int(std::floor(c.y() - rMm / sy - 1))), y1 = std::min(img.height - 1, int(std::ceil(c.y() + rMm / sy + 1)));
    double sum = 0, top = -1e300;
    int n = 0;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const double dx = (x + 0.5 - c.x()) * sx, dy = (y + 0.5 - c.y()) * sy;
            if (dx * dx + dy * dy > rMm * rMm)
                continue;
            const double v = img.valueAt(x, y);
            if (std::isnan(v))
                continue;
            sum += v;
            top = std::max(top, v);
            ++n;
        }
    if (n == 0) {   // cálculo menor que um pixel: o pixel do centro
        const int x = std::clamp(int(c.x()), 0, img.width - 1), y = std::clamp(int(c.y()), 0, img.height - 1);
        sum = top = img.valueAt(x, y);
        n = 1;
    }
    *mean = sum / n;
    *max = top;
    return true;
}

double hazlingerVolume(double b)
{
    return 0.365 * b * b * b - 4.529 * b * b + 159.723 * b - 88.377;
}

double nascet(double residual, double distal)
{
    return distal > 0 ? std::clamp(100 * (1 - residual / distal), 0.0, 100.0) : 0;
}

double ecst(double residual, double bulb)
{
    return bulb > 0 ? std::clamp(100 * (1 - residual / bulb), 0.0, 100.0) : 0;
}

int calyxGroup(double z, double zUpper, double zLower)
{
    const double hi = std::max(zUpper, zLower), lo = std::min(zUpper, zLower);
    if (hi - lo < 1e-6)
        return 1;
    const double t = (z - lo) / (hi - lo);
    return t > 2.0 / 3 ? 2 : t < 1.0 / 3 ? 0 : 1;
}

double taGtDistance(const Point& a, const Point& b, const Point& g, const Point& t)
{
    // direção da linha condilar no plano da imagem em que foi traçada (sem a componente fora do plano)
    Vec3 u = b.world - a.world;
    const Vec3 n = a.normal.length() > 0 ? a.normal.normalized() : Vec3(0, 0, 1);
    u = u - n * u.dot(n);
    if (u.length() < 1e-9)
        return 0;
    u = u.normalized();
    return std::abs((t.world - g.world).dot(u));
}

QString ribLabel(bool right, int number)
{
    return QStringLiteral("%1%2").arg(right ? QLatin1Char('D') : QLatin1Char('E')).arg(number);
}

Result compute(Kind k, const QVector<Mark>& m, const Options& opt)
{
    Result r;
    switch (k) {
    case Kind::TaGt: {
        const Mark *line = done(m, 0), *g = done(m, 1), *t = done(m, 2);
        if (line)
            r.details << QStringLiteral("Linha condilar posterior marcada");
        if (line && g && t) {
            const double d = taGtDistance(line->a, line->b, g->a, t->a);
            const QString cls = d < 15 ? QStringLiteral("dentro da normalidade")
                                : d <= 20 ? QStringLiteral("limítrofe")
                                          : QStringLiteral("aumentada");
            const QString side = sideWord(opt);
            r.details << QStringLiteral("TA-GT = %1 mm").arg(num(d));
            r.details << QStringLiteral("Referência (TC): normal até 15 mm; 15 a 20 mm limítrofe; acima de 20 mm aumentada "
                                        "(na RM os valores costumam ser alguns milímetros menores).");
            r.text = QStringLiteral("Distância entre a tuberosidade anterior da tíbia e a garganta troclear (TA-GT)%1 de %2 mm, %3.")
                         .arg(side.isEmpty() ? QString() : QStringLiteral(" do joelho ") + side, num(d), cls);
        }
        break;
    }
    case Kind::Carotid: {
        const Mark *lumen = done(m, 0), *distal = done(m, 1), *bulb = done(m, 2);
        if (lumen)
            r.details << QStringLiteral("Luz residual: %1 mm").arg(num(lumen->lengthMm()));
        if (distal)
            r.details << QStringLiteral("ACI distal: %1 mm").arg(num(distal->lengthMm()));
        if (bulb)
            r.details << QStringLiteral("Bulbo estimado: %1 mm").arg(num(bulb->lengthMm()));
        if (lumen && distal && complete(k, m)) {
            const double a = lumen->lengthMm(), n = nascet(a, distal->lengthMm());
            const QString grade = n < 50 ? QStringLiteral("inferior a 50%") : n < 70 ? QStringLiteral("de 50 a 69%")
                                                                                       : QStringLiteral("igual ou superior a 70%");
            const QString side = sideWord(opt, true);
            r.details << QStringLiteral("NASCET = (1 − luz residual ÷ ACI distal) × 100 = %1%").arg(num(n, 0));
            QString t = QStringLiteral("Artéria carótida interna%1: redução luminal de %2% pelo critério NASCET (luz residual de "
                                       "%3 mm; carótida interna distal de %4 mm)")
                            .arg(side.isEmpty() ? QString() : QLatin1Char(' ') + side, num(n, 0), num(a), num(distal->lengthMm()));
            if (bulb) {
                const double e = ecst(a, bulb->lengthMm());
                r.details << QStringLiteral("ECST = (1 − luz residual ÷ bulbo) × 100 = %1%").arg(num(e, 0));
                t += QStringLiteral(" e de %1% pelo critério ECST (diâmetro estimado do bulbo de %2 mm)")
                         .arg(num(e, 0), num(bulb->lengthMm()));
            }
            t += QStringLiteral(", estenose %1 (NASCET).").arg(grade);
            r.text = t;
            r.details << QStringLiteral("NASCET: < 50% leve; 50–69% moderada; ≥ 70% acentuada.");
        }
        break;
    }
    case Kind::RenalStone: {
        const Mark *stone = done(m, 0), *up = done(m, 1), *low = done(m, 2);
        if (!stone)
            break;
        const double size = stone->lengthMm();
        r.details << QStringLiteral("Maior diâmetro: %1 mm").arg(num(size));
        if (stone->hasDensity)
            r.details << QStringLiteral("Densidade: média %1 UH, máxima %2 UH").arg(num(stone->huMean, 0), num(stone->huMax, 0));
        if (!complete(k, m))
            break;
        const QString side = sideWord(opt);
        const QString kidney = side.isEmpty() ? QStringLiteral("do rim") : QStringLiteral("do rim ") + side;
        QString where;
        if (up && low) {
            static const QString groups[] = {QStringLiteral("inferior"), QStringLiteral("médio"), QStringLiteral("superior")};
            const Vec3 c = (stone->a.world + stone->b.world) * 0.5;
            const int g = calyxGroup(c.z, up->a.world.z, low->a.world.z);
            where = QStringLiteral("no grupamento calicinal %1 %2").arg(groups[g], kidney);
            r.details << QStringLiteral("Grupamento sugerido pela altura entre os polos (terços): %1").arg(groups[g]);
            const double len = (up->a.world - low->a.world).length();
            r.details << QStringLiteral("Distância entre os polos: %1 cm").arg(num(len / 10));
        } else {
            where = QStringLiteral("no rim") + (side.isEmpty() ? QString() : QLatin1Char(' ') + side);
            r.details << QStringLiteral("Marque os dois polos para sugerir o grupamento calicinal.");
        }
        QString t = QStringLiteral("Cálculo %1, medindo %2 mm").arg(where, num(size));
        if (stone->hasDensity)
            t += QStringLiteral(", com densidade média de %1 UH (máxima de %2 UH)").arg(num(stone->huMean, 0), num(stone->huMax, 0));
        r.text = t + QLatin1Char('.');
        break;
    }
    case Kind::PleuralEffusion: {
        const Mark* b = done(m, 0);
        if (!b)
            break;
        const double cm = b->lengthMm() / 10;
        const double v = hazlingerVolume(cm);
        const QString side = sideWord(opt);
        r.details << QStringLiteral("b = %1 cm").arg(num(cm));
        r.details << QStringLiteral("Volume = 0,365 × b³ − 4,529 × b² + 159,723 × b − 88,377 = %1 mL").arg(num(std::max(0.0, v), 0));
        if (std::abs(b->a.normal.z) < 0.9)
            r.details << QStringLiteral("Atenção: a fórmula usa a espessura medida no plano axial.");
        r.details << QStringLiteral("Hazlinger M, Ctvrtlik F, Langova K, Herman M. Quantification of pleural effusion on CT by "
                                    "simple measurement. Biomed Pap Med Fac Univ Palacky Olomouc Czech Repub. 2014;158(1):107-11. "
                                    "doi: 10.5507/bp.2012.042.");
        const QString vol = v < 10 ? QStringLiteral("inferior a 10 mL")
                                   : QStringLiteral("em cerca de %1 mL").arg(num(std::round(v / 10) * 10, 0));
        r.text = QStringLiteral("Derrame pleural%1 com espessura máxima de %2 cm no plano axial, volume estimado %3 "
                                "(fórmula de Hazlinger et al.).")
                     .arg(side.isEmpty() ? QString() : QLatin1Char(' ') + side, num(cm), vol);
        break;
    }
    case Kind::Ribs: {
        std::map<int, int> right, left;   // número → contagem
        for (const Mark& x : m) {
            if (!x.done || x.label.size() < 2)
                continue;
            const int n = x.label.mid(1).toInt();
            (x.label.startsWith(QLatin1Char('D')) ? right : left)[n]++;
        }
        auto range = [](const std::map<int, int>& s) {
            if (s.empty())
                return QString();
            return s.size() == 1 ? QStringLiteral("%1º arco").arg(s.begin()->first)
                                 : QStringLiteral("%1º ao %2º arco (%3 marcados)").arg(s.begin()->first).arg(s.rbegin()->first).arg(s.size());
        };
        QStringList parts;
        if (!right.empty())
            parts << QStringLiteral("à direita, %1").arg(range(right));
        if (!left.empty())
            parts << QStringLiteral("à esquerda, %1").arg(range(left));
        if (!parts.isEmpty()) {
            r.text = QStringLiteral("Contagem dos arcos costais: %1.").arg(parts.join(QStringLiteral("; ")));
            r.details << QStringLiteral("Direita: %1 · Esquerda: %2").arg(right.size()).arg(left.size());
        }
        break;
    }
    }
    return r;
}

} // namespace guided
