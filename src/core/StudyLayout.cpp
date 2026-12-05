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
} // namespace

bool Layout::isEmpty() const
{
    return std::none_of(cells.begin(), cells.end(), [](const Cell& c) { return !c.seriesUid.isEmpty(); });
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
        cells.append(QJsonObject{{QStringLiteral("serie"), c.seriesUid},
                                 {QStringLiteral("descricao"), c.description},
                                 {QStringLiteral("imagem"), c.index}});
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
    for (const QJsonValue& v : o.value(QStringLiteral("quadros")).toArray()) {
        const QJsonObject c = v.toObject();
        l.cells.push_back({c.value(QStringLiteral("serie")).toString(), c.value(QStringLiteral("descricao")).toString(),
                           c.value(QStringLiteral("imagem")).toInt()});
    }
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

std::vector<SeriesPtr> resolve(const Layout& layout, const StudyInfo& study)
{
    std::vector<SeriesPtr> out(layout.cells.size());
    std::vector<bool> used(study.series.size(), false);
    // 1º pelo UID; depois, pela descrição, para os que faltaram
    for (int pass = 0; pass < 2; ++pass)
        for (size_t i = 0; i < layout.cells.size(); ++i) {
            const Cell& c = layout.cells[i];
            if (out[i] || c.seriesUid.isEmpty())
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
