#include "HangingProtocol.h"
#include <QDate>
#include "DicomUtils.h"
#include "ImageCache.h"

#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace hanging {

MammoView classifyView(const QString& v)
{
    const QString s = v.trimmed().toUpper();
    if (s == QLatin1String("CC") || s.startsWith(QLatin1String("XCC")) || s == QLatin1String("FB"))
        return MammoView::CC;
    if (s == QLatin1String("MLO") || s == QLatin1String("LMO"))
        return MammoView::MLO;
    if (s == QLatin1String("ML") || s == QLatin1String("LM"))
        return MammoView::Lateral;
    return MammoView::Unknown;
}

bool isMammoStudy(const StudyPtr& study)
{
    return study && study->hasModality(QStringLiteral("MG"));
}

MammoSet collectMammo(const StudyPtr& study)
{
    MammoSet set;
    std::optional<MammoImage> rLat, lLat;
    if (!study)
        return set;
    auto pick = [](std::optional<MammoImage>& slot, const SeriesPtr& s, const ImageRef& r) {
        // Repetição da mesma incidência: fica a de maior InstanceNumber (normalmente a refeita)
        if (!slot || r.instanceNumber >= slot->ref.instanceNumber)
            slot = MammoImage{s, r};
    };
    for (const SeriesPtr& s : study->series) {
        if (s->modality != QLatin1String("MG"))
            continue;
        for (const ImageRef& r : s->images) {
            if (r.frame != 0)
                continue; // tomossíntese/multiframe: fora do protocolo 2D
            const bool right = r.laterality.startsWith(QLatin1Char('R'));
            const bool left = r.laterality.startsWith(QLatin1Char('L'));
            if (!right && !left)
                continue;
            switch (classifyView(r.viewPosition)) {
            case MammoView::CC: pick(right ? set.rcc : set.lcc, s, r); break;
            case MammoView::MLO: pick(right ? set.rmlo : set.lmlo, s, r); break;
            case MammoView::Lateral: pick(right ? rLat : lLat, s, r); break;
            default: break;
            }
        }
    }
    if (!set.rmlo)
        set.rmlo = rLat;
    if (!set.lmlo)
        set.lmlo = lLat;
    return set;
}

static std::optional<bool> chestWallFromOrientation(const QString& po)
{
    const QStringList parts = po.split(QLatin1Char('\\'));
    if (parts.size() != 2)
        return std::nullopt;
    // Primeiro valor: direção do paciente para a direita da imagem
    if (parts[0].contains(QLatin1Char('A')))
        return false; // anterior (mamilo) à direita: parede torácica à esquerda
    if (parts[0].contains(QLatin1Char('P')))
        return true;
    return std::nullopt;
}

static bool chestWallFromPixels(const ImageRef& ref)
{
    ImagePtr img = ImageCache::instance().get(ref);
    if (!img || img->isColor || img->width < 10)
        return false;
    const int w = img->width, h = img->height;
    // A parede torácica é a borda coberta de tecido em toda a altura; o lado do mamilo é quase só fundo.
    // Tecido é mais claro em MONOCHROME2 (valores altos) e mais escuro em MONOCHROME1.
    const int strip = std::max(1, w / 10);
    double left = 0, right = 0;
    for (int y = 0; y < h; y += 2)
        for (int x = 0; x < strip; ++x) {
            left += img->valueAt(x, y);
            right += img->valueAt(w - 1 - x, y);
        }
    return img->monochrome1 ? right < left : right > left;
}

bool chestWallOnRight(const ImageRef& ref)
{
    if (auto o = chestWallFromOrientation(ref.patientOrientation))
        return *o;
    return chestWallFromPixels(ref);
}

ViewSlot mammoSlot(const StudyPtr& study, const std::optional<MammoImage>& img, const QString& caption)
{
    ViewSlot slot;
    slot.study = study;
    slot.caption = caption;
    if (!img)
        return slot;
    // Série virtual com uma única imagem: o viewport exibe exatamente esta incidência
    auto s = std::make_shared<SeriesInfo>(*img->series);
    s->images = {img->ref};
    s->description = img->ref.laterality + QLatin1Char(' ') + img->ref.viewPosition;
    slot.series = s;

    const bool right = img->ref.laterality.startsWith(QLatin1Char('R'));
    const bool wallRight = chestWallOnRight(img->ref);
    slot.flipH = right ? !wallRight : wallRight;
    slot.alignH = right ? +1 : -1;
    const QStringList po = img->ref.patientOrientation.split(QLatin1Char('\\'));
    slot.flipV = po.size() == 2 && po[1].contains(QLatin1Char('H')); // cabeça embaixo: inverte
    return slot;
}

QString studyCaption(const StudyPtr& study, bool prior)
{
    if (!study)
        return {};
    return (prior ? QStringLiteral("ANTERIOR ") : QStringLiteral("ATUAL ")) + dicomutil::formatDate(study->studyDate);
}

QString studyRank(const StudyPtr& study, const std::vector<StudyPtr>& all)
{
    if (!study)
        return {};
    // datas distintas do paciente, da mais recente para a mais antiga (sem data = "" fica no fim)
    std::vector<QString> dates{study->studyDate};
    for (const StudyPtr& s : all)
        if (s && s != study && s->studyUid != study->studyUid && samePatient(s, study))
            dates.push_back(s->studyDate);
    std::sort(dates.begin(), dates.end(), [](const QString& a, const QString& b) { return a > b; });
    dates.erase(std::unique(dates.begin(), dates.end()), dates.end());
    const auto it = std::find(dates.begin(), dates.end(), study->studyDate);
    const int pos = int(it - dates.begin());
    return pos == 0 ? QStringLiteral("ATUAL") : QStringLiteral("ANTERIOR %1").arg(pos);
}

QString rankedCaption(const QString& rank, const StudyPtr& study, const QString& caption)
{
    if (rank.isEmpty())
        return caption;
    if (caption.isEmpty()) {
        const QString date = study ? dicomutil::formatDate(study->studyDate) : QString();
        return date.isEmpty() ? rank : rank + QStringLiteral(" · ") + date;
    }
    for (const QString word : {QStringLiteral("ATUAL "), QStringLiteral("ANTERIOR ")})
        if (caption.startsWith(word))
            return rank + QStringLiteral(" · ") + caption.mid(word.size());
    return caption;
}

QString intervalText(const QString& fromDate, const QString& toDate)
{
    const QDate a = QDate::fromString(fromDate, QStringLiteral("yyyyMMdd")), b = QDate::fromString(toDate, QStringLiteral("yyyyMMdd"));
    if (!a.isValid() || !b.isValid() || b < a)
        return {};
    const qint64 days = a.daysTo(b);
    if (days < 45)
        return days == 1 ? QStringLiteral("há 1 dia") : QStringLiteral("há %1 dias").arg(days);
    int months = (b.year() - a.year()) * 12 + (b.month() - a.month());
    if (b.day() < a.day())
        --months;
    const int years = months / 12, rest = months % 12;
    if (years == 0)
        return months == 1 ? QStringLiteral("há 1 mês") : QStringLiteral("há %1 meses").arg(months);
    QString t = years == 1 ? QStringLiteral("há 1 ano") : QStringLiteral("há %1 anos").arg(years);
    if (rest > 0)
        t += rest == 1 ? QStringLiteral(" e 1 mês") : QStringLiteral(" e %1 meses").arg(rest);
    return t;
}

std::vector<HangingPage> mammoPages(const StudyPtr& current, const StudyPtr& prior)
{
    std::vector<HangingPage> pages;
    const MammoSet cur = collectMammo(current);
    if (cur.empty())
        return pages;

    HangingPage four;
    four.name = QStringLiteral("Mamografia: 4 incidências");
    four.rows = 2;
    four.cols = 2;
    four.views = {mammoSlot(current, cur.rcc), mammoSlot(current, cur.lcc), mammoSlot(current, cur.rmlo),
                  mammoSlot(current, cur.lmlo)};
    pages.push_back(four);

    const MammoSet old = collectMammo(prior);
    if (!old.empty()) {
        const QString cc = studyCaption(current, false), pc = studyCaption(prior, true);
        HangingPage ccPage;
        ccPage.name = QStringLiteral("CC: atual × anterior");
        ccPage.rows = 2;
        ccPage.cols = 2;
        ccPage.views = {mammoSlot(current, cur.rcc, cc), mammoSlot(current, cur.lcc, cc),
                        mammoSlot(prior, old.rcc, pc), mammoSlot(prior, old.lcc, pc)};
        pages.push_back(ccPage);
        HangingPage mloPage = ccPage;
        mloPage.name = QStringLiteral("MLO: atual × anterior");
        mloPage.views = {mammoSlot(current, cur.rmlo, cc), mammoSlot(current, cur.lmlo, cc),
                         mammoSlot(prior, old.rmlo, pc), mammoSlot(prior, old.lmlo, pc)};
        pages.push_back(mloPage);
    }
    return pages;
}

bool samePatient(const StudyPtr& a, const StudyPtr& b)
{
    if (!a->patientId.isEmpty() && !b->patientId.isEmpty())
        return a->patientId == b->patientId;
    return !a->patientName.isEmpty() && a->patientName.compare(b->patientName, Qt::CaseInsensitive) == 0;
}

StudyPtr findPrior(const StudyPtr& current, const std::vector<StudyPtr>& all, const QString& modality)
{
    if (!current)
        return nullptr;
    const QString curKey = current->studyDate + current->studyTime;
    StudyPtr best;
    for (const StudyPtr& s : all) {
        if (s == current || s->studyUid == current->studyUid || !samePatient(s, current))
            continue;
        if (!modality.isEmpty() && !s->hasModality(modality))
            continue;
        const QString key = s->studyDate + s->studyTime;
        if (key >= curKey)
            continue;
        if (!best || key > best->studyDate + best->studyTime)
            best = s;
    }
    return best;
}

static QSet<QString> tokens(const QString& text)
{
    QSet<QString> out;
    static const QRegularExpression sep(QStringLiteral("[^A-Za-z0-9À-ÿ]+"));
    for (const QString& t : text.toLower().split(sep, Qt::SkipEmptyParts))
        out.insert(t);
    return out;
}

SeriesPtr bestMatch(const SeriesPtr& series, const StudyPtr& other)
{
    if (!series || !other)
        return nullptr;
    const QSet<QString> desc = tokens(series->description);
    SeriesPtr best;
    double bestScore = 0;
    for (const SeriesPtr& c : other->series) {
        if (c->modality != series->modality || c->images.empty())
            continue;
        double score = 1;
        if (series->hasOrientation && c->hasOrientation)
            score += std::abs(series->normal.dot(c->normal)) > 0.95 ? 3 : -2;
        const QSet<QString> cd = tokens(c->description);
        const int inter = int(QSet<QString>(desc).intersect(cd).size());
        const int uni = int(QSet<QString>(desc).unite(cd).size());
        if (uni > 0)
            score += 4.0 * inter / uni;
        if (!series->bodyPart.isEmpty() && series->bodyPart == c->bodyPart)
            score += 1;
        const double n1 = double(series->images.size()), n2 = double(c->images.size());
        score += std::min(n1, n2) / std::max(n1, n2);
        if (score > bestScore) {
            bestScore = score;
            best = c;
        }
    }
    return best;
}

HangingPage comparePage(const StudyPtr& current, const SeriesPtr& series, const StudyPtr& prior)
{
    HangingPage page;
    page.name = QStringLiteral("Comparação com exame anterior");
    page.rows = 1;
    page.cols = 2;
    ViewSlot a;
    a.study = current;
    a.series = series;
    a.caption = studyCaption(current, false);
    ViewSlot b;
    b.study = prior;
    b.series = bestMatch(series, prior);
    b.caption = b.series ? studyCaption(prior, true) : QStringLiteral("Sem série correspondente no anterior");
    const QString interval = intervalText(prior->studyDate, current->studyDate);
    if (b.series && !interval.isEmpty())
        b.caption += QStringLiteral(" (") + interval + QLatin1Char(')');
    page.views = {a, b};
    return page;
}

} // namespace hanging
