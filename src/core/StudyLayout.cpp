#include "StudyLayout.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>

namespace studylayout {

namespace {
constexpr int kMaxStudies = 300;

QJsonObject readAll()
{
    QFile f(storagePath());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

void writeAll(const QJsonObject& root)
{
    QDir().mkpath(QFileInfo(storagePath()).absolutePath());
    QSaveFile f(storagePath());
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    f.commit();
}

QJsonArray fromVec(const Vec3& v)
{
    return {v.x, v.y, v.z};
}

Vec3 toVec(const QJsonValue& v)
{
    const QJsonArray a = v.toArray();
    return {a.at(0).toDouble(), a.at(1).toDouble(), a.at(2).toDouble()};
}

QJsonObject toJson(const Cell& c)
{
    QJsonObject o{{QStringLiteral("serie"), c.seriesUid},
                  {QStringLiteral("descricao"), c.description},
                  {QStringLiteral("imagem"), c.index}};
    if (!c.studyUid.isEmpty())
        o[QStringLiteral("exame")] = c.studyUid;
    if (c.lost)
        o[QStringLiteral("calculada")] = true;
    if (c.reconPlane >= 0) {
        QJsonObject r{{QStringLiteral("plano"), c.reconPlane},
                      {QStringLiteral("modo"), c.reconMode},
                      {QStringLiteral("espessura"), c.reconThickness}};
        if (c.reconPlane == kObliquePlane) {
            r[QStringLiteral("u")] = fromVec(c.u);
            r[QStringLiteral("v")] = fromVec(c.v);
            r[QStringLiteral("inverso")] = c.reverse;
        }
        o[QStringLiteral("reconstrucao")] = r;
    }
    if (c.flipH || c.flipV || c.alignH)
        o[QStringLiteral("posicao")] = QJsonArray{c.flipH, c.flipV, c.alignH};
    return o;
}

Cell cellFrom(const QJsonObject& o)
{
    Cell c;
    c.seriesUid = o.value(QStringLiteral("serie")).toString();
    c.description = o.value(QStringLiteral("descricao")).toString();
    c.index = o.value(QStringLiteral("imagem")).toInt();
    c.studyUid = o.value(QStringLiteral("exame")).toString();
    c.lost = o.value(QStringLiteral("calculada")).toBool();
    const QJsonObject r = o.value(QStringLiteral("reconstrucao")).toObject();
    if (!r.isEmpty()) {
        c.reconPlane = r.value(QStringLiteral("plano")).toInt(-1);
        c.reconMode = std::clamp(r.value(QStringLiteral("modo")).toInt(), 0, 2);
        c.reconThickness = std::max(0.0, r.value(QStringLiteral("espessura")).toDouble());
        c.u = toVec(r.value(QStringLiteral("u")));
        c.v = toVec(r.value(QStringLiteral("v")));
        c.reverse = r.value(QStringLiteral("inverso")).toBool();
        const bool oblique = c.reconPlane == kObliquePlane && c.u.length() > 0.5 && c.v.length() > 0.5;
        if (!oblique && (c.reconPlane < 0 || c.reconPlane > 3))
            c.reconPlane = -1;
    }
    const QJsonArray p = o.value(QStringLiteral("posicao")).toArray();
    if (p.size() == 3) {
        c.flipH = p.at(0).toBool();
        c.flipV = p.at(1).toBool();
        c.alignH = std::clamp(p.at(2).toInt(), -1, 1);
    }
    return c;
}
} // namespace

bool Layout::isEmpty() const
{
    return std::none_of(cells.begin(), cells.end(), [](const Cell& c) { return !c.seriesUid.isEmpty() && c.studyUid.isEmpty(); });
}

QString storagePath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("layouts_exames.json"));
}

void save(const Layout& layout)
{
    if (layout.studyUid.isEmpty() || layout.isEmpty())
        return;
    QJsonObject root = readAll();
    QJsonArray cells;
    for (const Cell& c : layout.cells)
        cells.append(toJson(c));
    root[layout.studyUid] = QJsonObject{{QStringLiteral("linhas"), layout.rows},
                                        {QStringLiteral("colunas"), layout.cols},
                                        {QStringLiteral("ativo"), layout.active},
                                        {QStringLiteral("quadros"), cells},
                                        {QStringLiteral("gravado"), QDateTime::currentMSecsSinceEpoch()}};
    if (root.size() > kMaxStudies) {   // descarta os mais antigos
        QList<QPair<qint64, QString>> ages;
        for (auto it = root.begin(); it != root.end(); ++it)
            ages.append({qint64(it.value().toObject().value(QStringLiteral("gravado")).toDouble()), it.key()});
        std::sort(ages.begin(), ages.end());
        for (int i = 0; i < ages.size() - kMaxStudies; ++i)
            root.remove(ages[i].second);
    }
    writeAll(root);
}

bool load(const QString& studyUid, Layout* out)
{
    const QJsonObject o = readAll().value(studyUid).toObject();
    if (o.isEmpty())
        return false;
    Layout l;
    l.studyUid = studyUid;
    l.rows = std::clamp(o.value(QStringLiteral("linhas")).toInt(1), 1, 6);
    l.cols = std::clamp(o.value(QStringLiteral("colunas")).toInt(1), 1, 8);
    l.active = o.value(QStringLiteral("ativo")).toInt();
    for (const QJsonValue& v : o.value(QStringLiteral("quadros")).toArray())
        l.cells.push_back(cellFrom(v.toObject()));
    l.cells.resize(size_t(l.rows * l.cols));
    if (l.isEmpty())
        return false;
    *out = l;
    return true;
}

void remove(const QString& studyUid)
{
    QJsonObject root = readAll();
    if (root.contains(studyUid)) {
        root.remove(studyUid);
        writeAll(root);
    }
}

void saveLastGrid(int rows, int cols)
{
    QSettings s;
    s.setValue(QStringLiteral("ultimoLayout/linhas"), rows);
    s.setValue(QStringLiteral("ultimoLayout/colunas"), cols);
}

bool lastGrid(int* rows, int* cols)
{
    QSettings s;
    if (!s.contains(QStringLiteral("ultimoLayout/linhas")))
        return false;
    *rows = std::clamp(s.value(QStringLiteral("ultimoLayout/linhas")).toInt(), 1, 6);
    *cols = std::clamp(s.value(QStringLiteral("ultimoLayout/colunas")).toInt(), 1, 8);
    return true;
}

std::vector<SeriesPtr> resolve(const Layout& layout, const StudyInfo& study, bool exactOnly)
{
    std::vector<SeriesPtr> out(layout.cells.size());
    std::vector<bool> used(study.series.size(), false);
    // 1º pelo UID; depois, pela descrição, para os que faltaram
    for (int pass = 0; pass < (exactOnly ? 1 : 2); ++pass)
        for (size_t i = 0; i < layout.cells.size(); ++i) {
            const Cell& c = layout.cells[i];
            if (out[i] || c.seriesUid.isEmpty() || layout.owner(c) != study.studyUid)
                continue;
            for (size_t k = 0; k < study.series.size(); ++k) {
                const SeriesPtr& s = study.series[k];
                const bool match = pass == 0 ? s->seriesUid == c.seriesUid
                                             : (!used[k] && !c.description.isEmpty() && s->description == c.description
                                                && !s->seriesUid.contains(QLatin1Char(':')));
                if (match) {
                    out[i] = s;
                    used[k] = true;
                    break;
                }
            }
        }
    return out;
}

} // namespace studylayout
