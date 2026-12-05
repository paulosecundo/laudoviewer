#include "MeasureMatch.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

namespace mmatch {

namespace {
constexpr int kMaxStudies = 500;

QJsonObject readAll()
{
    QFile f(storagePath());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

bool writeAll(const QJsonObject& root)
{
    QDir().mkpath(QFileInfo(storagePath()).absolutePath());
    QSaveFile f(storagePath());
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    return f.commit();
}

QJsonObject toJson(const Record& r)
{
    QJsonArray d;
    for (double v : r.diametersMm)
        d.append(v);
    QJsonObject o{{QStringLiteral("nome"), r.name},     {QStringLiteral("tipo"), r.type},
                  {QStringLiteral("diametros"), d},     {QStringLiteral("resumo"), r.summary},
                  {QStringLiteral("contexto"), r.context}, {QStringLiteral("serie"), r.series}};
    o[QStringLiteral("seq")] = double(r.seq);
    if (r.hasCenter)
        o[QStringLiteral("centro")] = QJsonArray{r.center.x, r.center.y, r.center.z};
    return o;
}

Record fromJson(const QJsonObject& o)
{
    Record r;
    r.name = o.value(QStringLiteral("nome")).toString();
    r.seq = quint64(o.value(QStringLiteral("seq")).toDouble());
    r.type = o.value(QStringLiteral("tipo")).toInt();
    for (const QJsonValue& v : o.value(QStringLiteral("diametros")).toArray())
        r.diametersMm.push_back(v.toDouble());
    r.summary = o.value(QStringLiteral("resumo")).toString();
    r.context = o.value(QStringLiteral("contexto")).toString();
    r.series = o.value(QStringLiteral("serie")).toString();
    const QJsonArray c = o.value(QStringLiteral("centro")).toArray();
    if (c.size() == 3) {
        r.hasCenter = true;
        r.center = Vec3(c[0].toDouble(), c[1].toDouble(), c[2].toDouble());
    }
    return r;
}

StudyRecords studyFromJson(const QString& uid, const QJsonObject& o)
{
    StudyRecords s;
    s.studyUid = uid;
    s.patientKey = o.value(QStringLiteral("paciente")).toString();
    s.studyDate = o.value(QStringLiteral("data")).toString();
    s.description = o.value(QStringLiteral("descricao")).toString();
    for (const QJsonValue& v : o.value(QStringLiteral("medidas")).toArray())
        s.records << fromJson(v.toObject());
    return s;
}

QString brDate(const QString& yyyymmdd)
{
    const QDate d = QDate::fromString(yyyymmdd, QStringLiteral("yyyyMMdd"));
    return d.isValid() ? d.toString(QStringLiteral("dd/MM/yyyy")) : yyyymmdd;
}
} // namespace

QString storagePath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("medidas_exames.json"));
}

QString patientKey(const QString& id, const QString& name, const QString& birthDate)
{
    if (!id.trimmed().isEmpty())
        return QStringLiteral("id:") + id.trimmed();
    if (name.trimmed().isEmpty())
        return QString();
    return QStringLiteral("nome:") + name.trimmed().toUpper() + QLatin1Char('|') + birthDate.trimmed();
}

bool save(const StudyRecords& study)
{
    if (study.studyUid.isEmpty())
        return false;
    QJsonObject root = readAll();
    QJsonArray list;
    for (const Record& r : study.records)
        list.append(toJson(r));
    root[study.studyUid] = QJsonObject{{QStringLiteral("paciente"), study.patientKey},
                                       {QStringLiteral("data"), study.studyDate},
                                       {QStringLiteral("descricao"), study.description},
                                       {QStringLiteral("medidas"), list},
                                       {QStringLiteral("gravado"), QDateTime::currentMSecsSinceEpoch()}};
    if (root.size() > kMaxStudies) {
        QList<QPair<qint64, QString>> ages;
        for (auto it = root.begin(); it != root.end(); ++it)
            ages.append({qint64(it.value().toObject().value(QStringLiteral("gravado")).toDouble()), it.key()});
        std::sort(ages.begin(), ages.end());
        for (int i = 0; i < ages.size() - kMaxStudies; ++i)
            root.remove(ages[i].second);
    }
    return writeAll(root);
}

StudyRecords load(const QString& studyUid)
{
    const QJsonObject o = readAll().value(studyUid).toObject();
    if (o.isEmpty())
        return {};
    return studyFromJson(studyUid, o);
}

QVector<StudyRecords> priorStudies(const QString& key, const QString& beforeDate, const QString& excludeUid)
{
    QVector<StudyRecords> out;
    if (key.isEmpty())
        return out;
    const QJsonObject root = readAll();
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (it.key() == excludeUid)
            continue;
        const QJsonObject o = it.value().toObject();
        if (o.value(QStringLiteral("paciente")).toString() != key)
            continue;
        const QString date = o.value(QStringLiteral("data")).toString();
        if (!beforeDate.isEmpty() && !date.isEmpty() && date > beforeDate)
            continue;
        StudyRecords s = studyFromJson(it.key(), o);
        if (!s.records.isEmpty())
            out << s;
    }
    std::sort(out.begin(), out.end(), [](const StudyRecords& a, const StudyRecords& b) { return a.studyDate > b.studyDate; });
    return out;
}

bool renameRecord(const QString& studyUid, int index, const QString& name)
{
    QJsonObject root = readAll();
    QJsonObject o = root.value(studyUid).toObject();
    QJsonArray list = o.value(QStringLiteral("medidas")).toArray();
    if (index < 0 || index >= list.size())
        return false;
    QJsonObject r = list[index].toObject();
    r[QStringLiteral("nome")] = name;
    list[index] = r;
    o[QStringLiteral("medidas")] = list;
    root[studyUid] = o;
    return writeAll(root);
}

QVector<Candidate> candidates(const Record& current, const StudyRecords& prior, const Vec3& shift, double maxDistanceMm)
{
    QVector<Candidate> out;
    if (!current.hasCenter)
        return out;
    const Vec3 p = current.center + shift;
    for (int i = 0; i < prior.records.size(); ++i) {
        const Record& r = prior.records[i];
        if (!r.hasCenter || r.diametersMm.empty())
            continue;
        double d = (r.center - p).length();
        if (d > maxDistanceMm)
            continue;
        if (r.type != current.type)
            d += 10;
        out << Candidate{i, d};
    }
    std::sort(out.begin(), out.end(), [](const Candidate& a, const Candidate& b) { return a.distanceMm < b.distanceMm; });
    return out;
}

QString nextName(const QStringList& used)
{
    static const QRegularExpression re(QStringLiteral("^Lesão (\\d+)$"));
    int top = 0;
    for (const QString& n : used) {
        const auto m = re.match(n.trimmed());
        if (m.hasMatch())
            top = std::max(top, m.captured(1).toInt());
    }
    return QStringLiteral("Lesão %1").arg(top + 1);
}

double largestDiameter(const Record& r)
{
    return r.diametersMm.empty() ? 0 : *std::max_element(r.diametersMm.begin(), r.diametersMm.end());
}

double changePercent(const Record& current, const Record& prior)
{
    const double a = largestDiameter(current), b = largestDiameter(prior);
    return a > 0 && b > 0 ? 100 * (a - b) / b : 0;
}

QString priorText(const Record& current, const Record& prior, const QString& priorDate)
{
    const QLocale br(QLocale::Portuguese, QLocale::Brazil);
    const double b = largestDiameter(prior);
    if (b <= 0)
        return QString();
    QStringList dims;
    for (double v : prior.diametersMm)
        dims << br.toString(v, 'f', 1);
    QString t = QStringLiteral("anterior %1 mm").arg(dims.join(QStringLiteral(" × ")));
    if (!priorDate.isEmpty())
        t += QStringLiteral(" em %1").arg(brDate(priorDate));
    if (largestDiameter(current) > 0) {
        const double c = changePercent(current, prior);
        t += QStringLiteral("; %1%2%").arg(c >= 0 ? QStringLiteral("+") : QString(), br.toString(c, 'f', 1));
    }
    return t;
}

} // namespace mmatch
