#include "RecentStudies.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

namespace recent {

namespace {
const char* kKey = "exames/recentes";
}

QVector<Entry> load()
{
    QVector<Entry> out;
    const QJsonArray arr = QJsonDocument::fromJson(QSettings().value(QLatin1String(kKey)).toByteArray()).array();
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        Entry e;
        for (const QJsonValue& p : o.value(QStringLiteral("caminhos")).toArray())
            e.paths << p.toString();
        if (e.paths.isEmpty())
            continue;
        e.studyUid = o.value(QStringLiteral("uid")).toString();
        e.patientName = o.value(QStringLiteral("paciente")).toString();
        e.modalities = o.value(QStringLiteral("modalidade")).toString();
        e.description = o.value(QStringLiteral("descricao")).toString();
        e.studyDate = o.value(QStringLiteral("data")).toString();
        e.images = o.value(QStringLiteral("imagens")).toInt();
        e.openedAt = QDateTime::fromString(o.value(QStringLiteral("aberto")).toString(), Qt::ISODate);
        out.push_back(e);
    }
    return out;
}

void save(const QVector<Entry>& entries)
{
    QJsonArray arr;
    for (int i = 0; i < entries.size() && i < kMaxEntries; ++i) {
        const Entry& e = entries[i];
        arr.append(QJsonObject{{QStringLiteral("caminhos"), QJsonArray::fromStringList(e.paths)},
                               {QStringLiteral("uid"), e.studyUid},
                               {QStringLiteral("paciente"), e.patientName},
                               {QStringLiteral("modalidade"), e.modalities},
                               {QStringLiteral("descricao"), e.description},
                               {QStringLiteral("data"), e.studyDate},
                               {QStringLiteral("imagens"), e.images},
                               {QStringLiteral("aberto"), e.openedAt.toString(Qt::ISODate)}});
    }
    QSettings().setValue(QLatin1String(kKey), QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void add(const Entry& e)
{
    if (e.paths.isEmpty())
        return;
    QVector<Entry> list = load();
    for (int i = list.size() - 1; i >= 0; --i)
        if ((!e.studyUid.isEmpty() && list[i].studyUid == e.studyUid) || list[i].paths == e.paths)
            list.removeAt(i);
    Entry top = e;
    if (!top.openedAt.isValid())
        top.openedAt = QDateTime::currentDateTime();
    list.prepend(top);
    save(list);
}

void remove(int index)
{
    QVector<Entry> list = load();
    if (index < 0 || index >= list.size())
        return;
    list.removeAt(index);
    save(list);
}

void clear()
{
    QSettings().remove(QLatin1String(kKey));
}

QStringList compactPaths(const QStringList& paths, int maxPaths)
{
    if (paths.size() <= maxPaths)
        return paths;
    // pasta comum: o prefixo de diretório compartilhado por todos
    QString common = QFileInfo(paths.first()).absolutePath();
    for (const QString& p : paths) {
        const QString dir = QFileInfo(p).absolutePath();
        while (!common.isEmpty() && dir != common && !dir.startsWith(common + QLatin1Char('/')))
            common = common.contains(QLatin1Char('/')) ? common.left(common.lastIndexOf(QLatin1Char('/'))) : QString();
    }
    if (common.isEmpty() || !common.contains(QLatin1Char('/')) || common.endsWith(QLatin1Char(':')) || QDir(common).isRoot())
        return paths.mid(0, maxPaths);   // sem pasta comum útil: guarda parte (abre o que encontrar)
    return {common};
}

bool available(const Entry& e)
{
    for (const QString& p : e.paths)
        if (QFileInfo::exists(p))
            return true;
    return false;
}

} // namespace recent
