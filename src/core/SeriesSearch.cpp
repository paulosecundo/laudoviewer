#include "SeriesSearch.h"
#include "DicomUtils.h"
#include "DisplayOrientation.h"
#include <QStringList>
#include <algorithm>

namespace seriessearch {

QString normalized(const QString& text)
{
    QString out;
    for (const QChar c : text.normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing)
            out += c == QLatin1Char('^') ? QChar(QLatin1Char(' ')) : c.toLower();
    return out;
}

namespace {

// Número inteiro dentro do texto: não casa no meio de outro ("5" não acha "15"), mas aceita o início ("100" → "1000")
bool hasNumber(const QString& text, const QString& digits)
{
    for (qsizetype i = text.indexOf(digits); i >= 0; i = text.indexOf(digits, i + 1))
        if (i == 0 || !text[i - 1].isDigit())
            return true;
    return false;
}

} // namespace

bool matches(const StudyInfo& study, const SeriesInfo& s, const QString& query, bool hidePatient)
{
    const QStringList words = normalized(query).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty())
        return true;
    QStringList parts{s.description, s.modality, s.bodyPart};
    if (s.hasOrientation) {
        static const char* planes[] = {"axial transversal", "coronal", "sagital"};
        const int p = orient::dominantPlane(s.rowDir, s.colDir);
        if (p >= 0)
            parts << QString::fromLatin1(planes[p]);
    }
    if (s.description.trimmed().isEmpty())
        parts << QStringLiteral("serie");   // aparece na lista como "Série N"
    parts << study.studyDescription;
    const QString numbers = normalized(parts.join(QLatin1Char(' ')));
    if (!hidePatient)
        parts << study.patientName;
    const QString date = dicomutil::formatDate(study.studyDate);
    const QString text = normalized(parts.join(QLatin1Char(' ')) + QLatin1Char(' ') + date);
    return std::all_of(words.begin(), words.end(), [&](const QString& w) {
        const bool digits = std::all_of(w.begin(), w.end(), [](QChar c) { return c.isDigit(); });
        if (!digits)
            return text.contains(w);
        return w.toInt() == s.seriesNumber || hasNumber(numbers, w) || (w.size() == 4 && date.endsWith(w));
    });
}

} // namespace seriessearch
