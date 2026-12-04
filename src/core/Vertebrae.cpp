#include "Vertebrae.h"
#include <algorithm>
#include <cmath>

namespace vertebra {

const QStringList& sequence()
{
    static const QStringList seq = [] {
        QStringList s;
        for (int i = 1; i <= 7; ++i)
            s << QStringLiteral("C%1").arg(i);
        for (int i = 1; i <= 12; ++i)
            s << QStringLiteral("T%1").arg(i);
        for (int i = 1; i <= 5; ++i)
            s << QStringLiteral("L%1").arg(i);
        s << QStringLiteral("S1");
        return s;
    }();
    return seq;
}

int indexOf(const QString& name)
{
    return int(sequence().indexOf(name.trimmed().toUpper()));
}

QString next(const QString& name, int direction)
{
    const int i = indexOf(name);
    if (i < 0)
        return {};
    const int j = i + (direction >= 0 ? 1 : -1);
    return j >= 0 && j < sequence().size() ? sequence()[j] : QString();
}

std::vector<Label>& labels()
{
    static std::vector<Label> list;
    return list;
}

Label add(const QString& studyUid, const Vec3& pos, const QString& start, int direction)
{
    auto& list = labels();
    QString name;
    for (auto it = list.rbegin(); it != list.rend(); ++it)
        if (it->studyUid == studyUid) {
            name = next(it->name, direction);
            if (name.isEmpty())   // passou do fim da coluna: repete o último
                name = it->name;
            break;
        }
    if (name.isEmpty())
        name = indexOf(start) >= 0 ? start.trimmed().toUpper() : sequence().first();
    return addNamed(studyUid, pos, name);
}

Label addNamed(const QString& studyUid, const Vec3& pos, const QString& rawName)
{
    auto& list = labels();
    const QString name = rawName.trimmed().toUpper();
    list.erase(std::remove_if(list.begin(), list.end(),
                              [&](const Label& l) { return l.studyUid == studyUid && l.name == name; }),
               list.end());
    Label l{name, pos, studyUid};
    list.push_back(l);
    return l;
}

bool removeNear(const QString& studyUid, const Vec3& pos, double maxDistMm)
{
    auto& list = labels();
    int best = -1;
    double bestD = maxDistMm;
    for (int i = 0; i < int(list.size()); ++i) {
        if (list[size_t(i)].studyUid != studyUid)
            continue;
        const double d = (list[size_t(i)].pos - pos).length();
        if (d <= bestD) {
            bestD = d;
            best = i;
        }
    }
    if (best < 0)
        return false;
    list.erase(list.begin() + best);
    return true;
}

void removeLast(const QString& studyUid)
{
    auto& list = labels();
    for (int i = int(list.size()) - 1; i >= 0; --i)
        if (list[size_t(i)].studyUid == studyUid) {
            list.erase(list.begin() + i);
            return;
        }
}

void clear(const QString& studyUid)
{
    auto& list = labels();
    if (studyUid.isEmpty()) {
        list.clear();
        return;
    }
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Label& l) { return l.studyUid == studyUid; }),
               list.end());
}

std::vector<Label> forStudy(const QString& studyUid)
{
    std::vector<Label> out;
    for (const Label& l : labels())
        if (l.studyUid == studyUid)
            out.push_back(l);
    return out;
}

QString levelAt(const std::vector<Label>& list, const Vec3& p, double maxDistMm)
{
    QString best;
    double bestD = maxDistMm;
    for (const Label& l : list) {
        const double d = std::abs(l.pos.z - p.z);
        if (d <= bestD) {
            bestD = d;
            best = l.name;
        }
    }
    return best;
}

QString summary(const std::vector<Label>& list)
{
    if (list.empty())
        return {};
    std::vector<Label> s = list;
    std::sort(s.begin(), s.end(), [](const Label& a, const Label& b) { return indexOf(a.name) < indexOf(b.name); });
    QStringList names;
    for (const Label& l : s)
        names << l.name;
    return QStringLiteral("Vértebras marcadas (%1): %2").arg(s.size()).arg(names.join(QStringLiteral(", ")));
}

} // namespace vertebra
